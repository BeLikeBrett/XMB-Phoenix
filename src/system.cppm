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

/* The computer's own settings: sound devices, network, Bluetooth, the clock.
 *
 * It asks the tools a desktop already has (pactl, nmcli, bluetoothctl,
 * timedatectl). Everything here can take seconds, so call it from
 * a thread, or read the last known value through `watched`. OpenXMB's
 * system_controls.cpp (https://github.com/phenom64/OpenXMB) showed the way. */
module;

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

export module phoenix.system;

export namespace sys {

struct output {
    int code = -1;
    std::string out, err;
    [[nodiscard]] bool ok() const { return code == 0; }
};
/* Runs a program and waits for it. `input` is written to it and closed. */
output run(const std::vector<std::string>& command, std::string_view input = {},
    std::chrono::seconds patience = std::chrono::seconds(20));

/* What came of a change. The message is for the person, in either case. */
struct outcome {
    bool ok = false;
    std::string message;
};

// ---- Sound

struct sound_device {
    std::string id, name;
    bool current = false;
};
struct sound {
    bool available = false;
    int volume = 0;         // percent
    bool muted = false;
    std::vector<sound_device> outputs, inputs;
};
sound read_sound();
outcome use_output(const std::string& id);
outcome use_input(const std::string& id);
outcome set_volume(int percent);

// ---- Network

struct network {
    bool available = false; // NetworkManager is running
    bool has_wifi = false, wifi_on = false;
    bool connected = false, wireless = false;
    std::string profile;    // what NetworkManager keeps of it
    std::string name, address, subnet, router, dns, second_dns, mac;
    std::string security;   // of the wireless network, "" for an open one
    int signal = -1;        // percent, or -1
    std::string speed;      // of the link itself: "1000 Mbps"
};
struct wifi_network {
    std::string ssid;
    int signal = 0;         // percent
    bool secured = false, connected = false, saved = false;
    std::string security = {};      // "WPA2"
    bool hidden = false;    // entered by hand: it does not say it is there
    std::string profile = {};       // what NetworkManager keeps of it, if saved
    /* Work and school networks want a user name and a certificate too. */
    [[nodiscard]] bool enterprise() const { return security.contains("802.1X"); }
};
network read_network();
outcome set_wifi(bool on);
/* Fresh takes a few seconds; otherwise it is what the computer last heard. */
std::vector<wifi_network> scan_wifi(bool fresh);

/* What can be changed about a connection. The addresses mean something only
 * where that part is manual. */
struct connection_settings {
    bool manual_address = false;
    std::string address, subnet, router;
    bool manual_dns = false;
    std::string dns, second_dns;
    int mtu = 0;            // 0 is automatic
    bool connect_by_itself = true;
    bool operator==(const connection_settings&) const = default;
};
connection_settings read_settings(const std::string& profile);
/* Keeps what changed; a connection in use is made again with it. If that fails,
 * the old settings go back. */
outcome save_settings(const std::string& profile, const connection_settings& settings, bool in_use);
bool is_address(const std::string& text);
bool is_subnet(const std::string& text);

/* With settings, they are there from the start. */
outcome join_wifi(const wifi_network& network, const std::string& password,
    const std::optional<connection_settings>& settings = std::nullopt);
/* How far connecting is, while join_wifi runs. */
enum class joining { access_point, key, address };
joining join_progress();
outcome forget_wifi(const wifi_network& network);
/* "full", "limited", "portal", "none" or "unknown". */
std::string check_internet();

// ---- Bluetooth

struct bluetooth_device {
    std::string address, name;
    bool paired = false, connected = false;
    int battery = -1;       // percent, or -1
};
struct bluetooth {
    bool available = false, on = false;
    std::vector<bluetooth_device> devices;
};
/* With `scan`, looks around for new ones first; that takes eight seconds. */
bluetooth read_bluetooth(bool scan = false);
outcome connect_bluetooth(const bluetooth_device& device);
outcome disconnect_bluetooth(const std::string& address);
outcome remove_bluetooth(const std::string& address);

// ---- Clock

struct clock {
    bool available = false, automatic = false;
    std::string zone;
};
clock read_clock();
std::vector<std::string> time_zones();
outcome set_time_zone(const std::string& zone);
outcome set_automatic_time(bool on);

/* The last known value of something slow to read. get() never waits: it answers
 * with what it has and, if that is getting old, has a thread fetch a new one. */
template<typename T>
class watched {
    public:
        explicit watched(T (*read)()) : read(read) {}

        T get() {
            const std::scoped_lock lock(state->mutex);
            const auto now = std::chrono::steady_clock::now();
            if(!state->busy && (!state->known || now - state->when > std::chrono::seconds(3))) {
                state->busy = true;
                std::thread([state = state, read = read] {
                    T value = read();
                    const std::scoped_lock lock(state->mutex);
                    state->value = std::move(value);
                    state->when = std::chrono::steady_clock::now();
                    state->known = true;
                    state->busy = false;
                }).detach();
            }
            return state->value;
        }
        /* Shows a change at once, without waiting to read it back. */
        void set(T value) {
            const std::scoped_lock lock(state->mutex);
            state->value = std::move(value);
            state->known = true;
            state->when = std::chrono::steady_clock::now();
        }
    private:
        struct shared {
            std::mutex mutex;
            T value{};
            std::chrono::steady_clock::time_point when;
            bool known = false, busy = false;
        };
        std::shared_ptr<shared> state = std::make_shared<shared>();
        T (*read)();
};

}

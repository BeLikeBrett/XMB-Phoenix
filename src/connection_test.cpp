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
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netdb.h>
#include <linux/tcp.h>
#include <netinet/in.h>
#include <nlohmann/json.hpp>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

module phoenix.connection_test;

import phoenix.system;
import spdlog;

namespace sys {

struct connection_test::shared {
    mutable std::mutex mutex;
    connection_report report;
    std::atomic<bool> stop{false};

    void change(auto&& what) {
        const std::scoped_lock lock(mutex);
        what(report);
    }
};

namespace {

constexpr double transfer_seconds = 6.0;     // each way

using state = std::shared_ptr<connection_test::shared>;
using clock = std::chrono::steady_clock;

std::string setting(const char* name, const char* otherwise) {
    const char* value = std::getenv(name);
    return value != nullptr && *value != '\0' ? value : otherwise;
}

double seconds_since(clock::time_point t) { return std::chrono::duration<double>(clock::now() - t).count(); }

// ---- NAT and UPnP: one small UDP question each

struct udp {
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    udp() = default;
    ~udp() { if(fd >= 0) { close(fd); } }
    udp(const udp&) = delete;
    udp& operator=(const udp&) = delete;
    void send(const sockaddr_in& to, const void* data, std::size_t size) const {
        sendto(fd, data, size, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    }
    /* What came in, or nothing within that time. */
    [[nodiscard]] std::vector<unsigned char> receive(int milliseconds) const {
        pollfd p{fd, POLLIN, 0};
        std::vector<unsigned char> data;
        if(poll(&p, 1, milliseconds) > 0) {
            data.resize(2048);
            const auto n = recv(fd, data.data(), data.size(), 0);
            data.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        }
        return data;
    }
};

std::optional<sockaddr_in> find(const std::string& place, const char* otherwise_port) {
    const auto colon = place.rfind(':');
    const std::string host = place.substr(0, colon);
    const std::string port = colon == std::string::npos ? otherwise_port : place.substr(colon + 1);
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_DGRAM;
    if(getaddrinfo(host.c_str(), port.c_str(), &want, &found) != 0 || found == nullptr) {
        return std::nullopt;
    }
    sockaddr_in address{};
    std::memcpy(&address, found->ai_addr, sizeof(address));
    freeaddrinfo(found);
    return address;
}

/* The address this computer sends from towards there. Nothing is sent. */
in_addr_t own_address(const sockaddr_in& towards) {
    const udp s;
    sockaddr_in own{};
    socklen_t size = sizeof(own);
    if(connect(s.fd, reinterpret_cast<const sockaddr*>(&towards), sizeof(towards)) != 0
        || getsockname(s.fd, reinterpret_cast<sockaddr*>(&own), &size) != 0) {
        return 0;
    }
    return own.sin_addr.s_addr;
}

/* STUN (RFC 8489): "from which address and port do you see me?" */
std::optional<std::pair<std::uint32_t, std::uint16_t>> seen_from(const udp& s, const sockaddr_in& server) {
    constexpr std::array<unsigned char, 4> cookie{0x21, 0x12, 0xA4, 0x42};
    std::array<unsigned char, 20> question{0x00, 0x01, 0x00, 0x00};
    std::ranges::copy(cookie, question.begin() + 4);
    std::random_device random;
    std::ranges::generate(question.begin() + 8, question.end(), [&] { return static_cast<unsigned char>(random()); });
    for(int attempt = 0; attempt < 3; attempt++) {
        s.send(server, question.data(), question.size());
        const auto until = clock::now() + std::chrono::milliseconds(700);
        while(clock::now() < until) {
            const auto a = s.receive(static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(until - clock::now()).count()) + 1);
            // An answer, and to this question
            if(a.size() < 20 || a[0] != 0x01 || a[1] != 0x01 || !std::equal(question.begin() + 4, question.end(), a.begin() + 4)) {
                continue;
            }
            for(std::size_t at = 20; at + 4 <= a.size();) {
                const std::size_t type = a[at]*256u + a[at + 1], size = a[at + 2]*256u + a[at + 3];
                const auto* v = a.data() + at + 4;
                if(at + 4 + size > a.size()) {
                    break;
                }
                if((type == 0x0020 || type == 0x0001) && size >= 8 && v[1] == 0x01) {
                    const bool mixed = type == 0x0020;      // XOR-MAPPED-ADDRESS
                    std::array<unsigned char, 6> b{};
                    for(std::size_t i = 0; i < b.size(); i++) {
                        b[i] = v[2 + i] ^ (mixed ? cookie[i < 2 ? i : i - 2] : 0);
                    }
                    std::uint32_t address = 0;
                    std::memcpy(&address, b.data() + 2, 4);
                    return std::pair{address, static_cast<std::uint16_t>(b[0]*256u + b[1])};
                }
                at += 4 + (size + 3)/4*4;
            }
        }
    }
    return std::nullopt;
}

void test_nat(const state& st) {
    const auto places = setting("PHOENIX_STUN_SERVERS", "stun.cloudflare.com:3478,stun.l.google.com:19302");
    const auto comma = places.find(',');
    const auto one = find(places.substr(0, comma), "3478");
    const auto two = comma == std::string::npos ? std::nullopt : find(places.substr(comma + 1), "3478");
    int type = 0;
    if(one && two) {
        const udp s;                // one socket, so the router sees one sender
        const auto a = seen_from(s, *one);
        const auto b = a ? seen_from(s, *two) : std::nullopt;
        if(a && b) {
            type = a->first == own_address(*one) ? 1 : *a == *b ? 2 : 3;
        }
    }
    st->change([&](auto& r) { r.nat_type = type; r.nat = type > 0 ? step::succeeded : step::failed; });
}

void test_upnp(const state& st) {
    /* Asked of everybody, as it should be, and of the router itself: a firewall on
     * this computer lets the second answer through and often not the first. */
    const std::string question = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    const udp s;
    std::vector<std::string> places;
    if(const auto other = setting("PHOENIX_UPNP_ADDRESS", ""); !other.empty()) {
        places.push_back(other);
    } else {
        places.emplace_back("239.255.255.250");
        if(const auto router = read_network().router; !router.empty()) {
            places.push_back(router);
        }
    }
    bool found = false;
    for(int attempt = 0; attempt < 2 && !found && !st->stop; attempt++) {
        for(const auto& place : places) {
            if(const auto to = find(place, "1900")) {
                s.send(*to, question.data(), question.size());
            }
        }
        const auto start = clock::now();
        while(!found && seconds_since(start) < 1.3) {
            const auto a = s.receive(200);
            found = std::string(a.begin(), a.end()).contains("InternetGatewayDevice");
        }
    }
    st->change([&](auto& r) { r.upnp = found ? step::succeeded : step::failed; });
}

// ---- HTTP

struct easy {
    CURL* handle = curl_easy_init();
    easy() = default;
    ~easy() { curl_easy_cleanup(handle); }
    easy(const easy&) = delete;
    easy& operator=(const easy&) = delete;
};

/* Noise, so that nothing on the way can pack it smaller. */
const std::string& noise() {
    static const std::string data = [] {
        std::string s(1 << 20, '\0');
        std::mt19937_64 random(20061111);
        for(std::size_t i = 0; i + 8 <= s.size(); i += 8) {
            const auto v = random();
            std::memcpy(s.data() + i, &v, 8);
        }
        return s;
    }();
    return data;
}

struct counter {
    std::uint64_t bytes = 0;
    std::size_t at = 0;
};

/* What the other side says it has received. What was handed to the system to send
 * is ahead of that by all that still waits in its buffers. */
struct confirmed {
    std::vector<curl_socket_t> open;
    std::uint64_t closed = 0;

    static std::uint64_t of(curl_socket_t s) {
        tcp_info info{};
        socklen_t size = sizeof(info);
        const bool known = getsockopt(s, IPPROTO_TCP, TCP_INFO, &info, &size) == 0
            && size >= offsetof(tcp_info, tcpi_bytes_acked) + sizeof(info.tcpi_bytes_acked);
        return known ? info.tcpi_bytes_acked : 0;
    }
    [[nodiscard]] std::uint64_t bytes() const {
        std::uint64_t sum = closed;
        for(const auto s : open) { sum += of(s); }
        return sum;
    }
    static curl_socket_t opening(void* self, curlsocktype, curl_sockaddr* a) {
        const auto s = socket(a->family, a->socktype | SOCK_CLOEXEC, a->protocol);
        if(s >= 0) { static_cast<confirmed*>(self)->open.push_back(s); }
        return s >= 0 ? s : CURL_SOCKET_BAD;
    }
    static int closing(void* self, curl_socket_t s) {
        auto& c = *static_cast<confirmed*>(self);
        c.closed += of(s);
        std::erase(c.open, s);
        return close(s);
    }
};
std::size_t take(char*, std::size_t size, std::size_t n, void* to) {
    static_cast<counter*>(to)->bytes += size*n;
    return size*n;
}
std::size_t drop(char*, std::size_t size, std::size_t n, void*) { return size*n; }
std::size_t give(char* to, std::size_t size, std::size_t n, void* from) {
    auto& c = *static_cast<counter*>(from);
    const auto& data = noise();
    c.at = c.at >= data.size() ? 0 : c.at;
    const auto count = std::min(size*n, data.size() - c.at);
    std::memcpy(to, data.data() + c.at, count);
    c.at += count;
    return count;
}

/* Where the speed is measured. */
struct place {
    std::string name, down, up, ping;
};

place cloudflare(const std::string& at) { return {at, at + "/__down?bytes=50000000", at + "/__up", at + "/__down?bytes=0"}; }

/* The servers to use, best first: the nearest of LibreSpeed's public ones, which are there
 * for programs like this, then Cloudflare's, which turns an address away for an hour
 * after a few tests. */
std::vector<place> places_to_ask(const state& st) {
    std::vector<place> found;
    std::string list;
    {
        const easy e;
        const auto url = setting("PHOENIX_SPEED_LIST", "https://librespeed.org/backend-servers/servers.php");
        curl_easy_setopt(e.handle, CURLOPT_URL, url.c_str());
        curl_easy_setopt(e.handle, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(e.handle, CURLOPT_TIMEOUT, 4L);
        curl_easy_setopt(e.handle, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(e.handle, CURLOPT_MAXFILESIZE, 1L << 20);
        curl_easy_setopt(e.handle, CURLOPT_WRITEFUNCTION, +[](char* data, std::size_t size, std::size_t n, void* to) -> std::size_t {
            auto& text = *static_cast<std::string*>(to);
            if(text.size() + size*n > (1u << 20)) { return 0; }
            text.append(data, size*n);
            return size*n;
        });
        curl_easy_setopt(e.handle, CURLOPT_WRITEDATA, &list);
        if(const auto code = curl_easy_perform(e.handle); code != CURLE_OK) {
            spdlog::warn("Connection test: no list of servers: {}", curl_easy_strerror(code));
            list.clear();
        }
    }
    const auto servers = nlohmann::json::parse(list, nullptr, false);
    for(const auto& s : servers.is_array() ? servers : nlohmann::json::array()) {
        const auto text = [&](const char* key) {
            const auto at = s.is_object() ? s.find(key) : s.end();
            return s.is_object() && at != s.end() && at->is_string() ? at->get<std::string>() : std::string{};
        };
        std::string at = text("server");
        if(at.starts_with("//")) { at = "https:" + at; }
        if(!at.starts_with("http") || text("dlURL").empty() || text("ulURL").empty() || text("pingURL").empty() || found.size() >= 64) {
            continue;
        }
        if(!at.ends_with('/')) { at += '/'; }
        found.push_back({text("name"), at + text("dlURL") + "?ckSize=100", at + text("ulURL"), at + text("pingURL")});
    }

    // All are called at once; how long a connection takes to open says how far away one is.
    std::vector<std::pair<double, std::size_t>> near;
    CURLM* multi = curl_multi_init();
    std::deque<easy> all(found.size());
    for(std::size_t i = 0; i < all.size(); i++) {
        auto* h = all[i].handle;
        curl_easy_setopt(h, CURLOPT_URL, found[i].ping.c_str());
        curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, &drop);
        curl_easy_setopt(h, CURLOPT_PRIVATE, reinterpret_cast<char*>(i));
        curl_multi_add_handle(multi, h);
    }
    const auto start = clock::now();
    int running = static_cast<int>(all.size());
    while(running > 0 && !st->stop && seconds_since(start) < (near.empty() ? 3.0 : 0.8)) {
        curl_multi_perform(multi, &running);
        int left = 0;
        while(const CURLMsg* m = curl_multi_info_read(multi, &left)) {
            char* which = nullptr;
            curl_off_t looked_up = 0, connected = 0;
            curl_easy_getinfo(m->easy_handle, CURLINFO_PRIVATE, &which);
            curl_easy_getinfo(m->easy_handle, CURLINFO_NAMELOOKUP_TIME_T, &looked_up);
            curl_easy_getinfo(m->easy_handle, CURLINFO_CONNECT_TIME_T, &connected);
            if(m->msg == CURLMSG_DONE && m->data.result == CURLE_OK) {
                near.emplace_back(static_cast<double>(connected - looked_up), reinterpret_cast<std::size_t>(which));
            }
        }
        curl_multi_poll(multi, nullptr, 0, 10, nullptr);
    }
    for(auto& e : all) { curl_multi_remove_handle(multi, e.handle); }
    curl_multi_cleanup(multi);

    std::ranges::sort(near);
    std::vector<place> best;
    for(const auto& [time, i] : near) {
        if(best.size() < 3) { best.push_back(found[i]); }
    }
    best.push_back(cloudflare(setting("PHOENIX_SPEED_SERVER", "https://speed.cloudflare.com")));
    return best;
}

/* Several connections at once, for as long as transfer_seconds. The first part is not counted:
 * a connection starts slowly and finds its speed. */
bool transfer(const state& st, const place& server, bool up) {
    constexpr int connections = 6;
    constexpr double settling = 1.5;
    constexpr curl_off_t up_size = 20'000'000;
    const std::string& url = up ? server.up : server.down;

    counter counted;
    confirmed sent;
    const auto so_far = [&] { return up ? sent.bytes() : counted.bytes; };
    CURLM* multi = curl_multi_init();
    curl_slist* headers = curl_slist_append(nullptr, "Expect:");
    headers = curl_slist_append(headers, "Content-Type: application/octet-stream");
    std::array<easy, connections> all;
    for(auto& e : all) {
        curl_easy_setopt(e.handle, CURLOPT_URL, url.c_str());
        curl_easy_setopt(e.handle, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(e.handle, CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(e.handle, CURLOPT_FAILONERROR, 1L);
        // Over HTTP/2 they would all share one connection.
        curl_easy_setopt(e.handle, CURLOPT_HTTP_VERSION, static_cast<long>(CURL_HTTP_VERSION_1_1));
        if(up) {
            curl_easy_setopt(e.handle, CURLOPT_POST, 1L);
            curl_easy_setopt(e.handle, CURLOPT_POSTFIELDSIZE_LARGE, up_size);
            curl_easy_setopt(e.handle, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(e.handle, CURLOPT_READFUNCTION, &give);
            curl_easy_setopt(e.handle, CURLOPT_READDATA, &counted);
            curl_easy_setopt(e.handle, CURLOPT_WRITEFUNCTION, &drop);
            curl_easy_setopt(e.handle, CURLOPT_OPENSOCKETFUNCTION, &confirmed::opening);
            curl_easy_setopt(e.handle, CURLOPT_OPENSOCKETDATA, &sent);
            curl_easy_setopt(e.handle, CURLOPT_CLOSESOCKETFUNCTION, &confirmed::closing);
            curl_easy_setopt(e.handle, CURLOPT_CLOSESOCKETDATA, &sent);
        } else {
            curl_easy_setopt(e.handle, CURLOPT_BUFFERSIZE, 256L*1024L);
            curl_easy_setopt(e.handle, CURLOPT_WRITEFUNCTION, &take);
            curl_easy_setopt(e.handle, CURLOPT_WRITEDATA, &counted);
        }
        curl_multi_add_handle(multi, e.handle);
    }

    const auto start = clock::now();
    std::deque<std::pair<double, std::uint64_t>> recent{{0.0, 0}};
    std::optional<std::pair<double, std::uint64_t>> from;
    double sampled = 0.0, mbps = 0.0;
    int failures = 0, running = connections;
    while(!st->stop && seconds_since(start) < transfer_seconds && running > 0) {
        curl_multi_perform(multi, &running);
        int left = 0;
        while(const CURLMsg* m = curl_multi_info_read(multi, &left)) {
            if(m->msg != CURLMSG_DONE) {
                continue;
            }
            CURL* done = m->easy_handle;
            const auto code = m->data.result;
            curl_multi_remove_handle(multi, done);
            if(code != CURLE_OK) {
                spdlog::warn("Connection test: {}: {}: {}", server.name, up ? "upload" : "download", curl_easy_strerror(code));
                failures++;
            }
            // A server that says no is not asked again.
            if(code != CURLE_HTTP_RETURNED_ERROR && failures < connections*2) {
                curl_multi_add_handle(multi, done);     // the next piece, on the same connection
                running++;
            }
        }
        curl_multi_poll(multi, nullptr, 0, 10, nullptr);
        const double t = seconds_since(start);
        if(!from && t >= settling) {
            from = {t, so_far()};
        }
        if(t - sampled >= 0.05) {
            sampled = t;
            const auto bytes = so_far();
            recent.emplace_back(t, bytes);
            while(recent.size() > 2 && t - recent.front().first > 0.4) { recent.pop_front(); }
            const auto rate = [&](const std::pair<double, std::uint64_t>& since) {
                // The first moments on their own say nothing: over 0.4 s at least.
                return static_cast<double>(bytes - since.second)*8.0/1e6/std::max(t - since.first, 0.4);
            };
            const double live = rate(recent.front());
            mbps = from && t - from->first > 0.4 ? rate(*from) : live;
            st->change([&](auto& r) {
                (up ? r.upload_mbps : r.download_mbps) = mbps;
            });
        }
    }
    const bool moved = so_far() > 0;
    for(auto& e : all) {
        curl_multi_remove_handle(multi, e.handle);
    }
    curl_multi_cleanup(multi);
    curl_slist_free_all(headers);
    /* Stopped early, by too many errors, is not a measurement. */
    return moved && seconds_since(start) >= transfer_seconds*0.95;
}

/* Small questions over one open connection; the middle one of the answers. */
std::optional<double> ping_time(const state& st, const place& server) {
    const easy e;
    curl_easy_setopt(e.handle, CURLOPT_URL, server.ping.c_str());
    curl_easy_setopt(e.handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(e.handle, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(e.handle, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(e.handle, CURLOPT_WRITEFUNCTION, &drop);
    if(const auto code = curl_easy_perform(e.handle); code != CURLE_OK) {
        spdlog::warn("Connection test: {}", curl_easy_strerror(code));
        return std::nullopt;
    }
    st->change([](auto& r) { r.internet = step::succeeded; r.ping = step::running; });
    std::vector<double> times;
    for(int i = 0; i < 9 && !st->stop; i++) {
        curl_off_t asked = 0, answered = 0;
        if(curl_easy_perform(e.handle) == CURLE_OK
            && curl_easy_getinfo(e.handle, CURLINFO_PRETRANSFER_TIME_T, &asked) == CURLE_OK
            && curl_easy_getinfo(e.handle, CURLINFO_STARTTRANSFER_TIME_T, &answered) == CURLE_OK) {
            times.push_back(static_cast<double>(answered - asked)/1000.0);
        }
    }
    if(times.empty()) {
        return 0.0;
    }
    std::ranges::nth_element(times, times.begin() + static_cast<std::ptrdiff_t>(times.size()/2));
    return times[times.size()/2];
}

void test(const state& st) {
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

    st->change([](auto& r) { r.address = step::running; });
    // Any address out there will do to ask which of ours it would leave from.
    sockaddr_in out{};
    out.sin_family = AF_INET;
    out.sin_port = htons(443);
    inet_pton(AF_INET, "1.1.1.1", &out.sin_addr);
    const bool address = own_address(out) != 0 || !read_network().address.empty();
    st->change([&](auto& r) {
        r.address = address ? step::succeeded : step::failed;
        if(address) {
            r.internet = r.upnp = r.nat = step::running;
        } else {
            r.internet = r.upnp = r.nat = r.ping = r.download = r.upload = step::failed;
            r.finished = true;
        }
    });
    if(!address) {
        return;
    }
    std::thread nat(test_nat, st), upnp(test_upnp, st);
    const auto places = places_to_ask(st);
    std::size_t at = 0;                 // the one in use
    auto answer = ping_time(st, places[at]);
    while(!answer && !st->stop && at + 1 < places.size()) {
        answer = ping_time(st, places[++at]);
    }
    /* One that refuses or breaks off is left for the next. */
    const auto measure = [&](bool up) {
        for(; !st->stop && at < places.size(); at++) {
            if(transfer(st, places[at], up)) {
                spdlog::info("Connection test: {} measured with {}", up ? "upload" : "download", places[at].name);
                return true;
            }
            st->change([&](auto& r) { (up ? r.upload_mbps : r.download_mbps) = 0.0; });
        }
        at = 0;
        return false;
    };
    if(!answer) {
        const bool portal = check_internet() == "portal";
        st->change([&](auto& r) {
            r.portal = portal;
            r.internet = r.ping = r.download = r.upload = step::failed;
        });
    } else {
        st->change([&](auto& r) {
            r.ping_ms = *answer;
            r.ping = *answer > 0.0 ? step::succeeded : step::failed;
            r.download = step::running;
        });
        // The two small ones first: they would be lost in the crowd.
        nat.join();
        upnp.join();
        const bool down = measure(false);
        st->change([&](auto& r) { r.download = down ? step::succeeded : step::failed; r.upload = step::running; });
        const bool up = measure(true);
        st->change([&](auto& r) { r.upload = up ? step::succeeded : step::failed; });
    }
    if(nat.joinable()) { nat.join(); }
    if(upnp.joinable()) { upnp.join(); }
    st->change([&](auto& r) {
        r.finished = true;
        if(!st->stop) {
            spdlog::info("Connection test: Internet {}, {:.0f} ms, down {:.1f} Mbps, up {:.1f} Mbps, NAT type {}, UPnP {}", r.internet == step::succeeded,
                r.ping_ms, r.download_mbps, r.upload_mbps, r.nat_type, r.upnp == step::succeeded);
        }
    });
}

}

connection_test::connection_test() : state(std::make_shared<shared>()) {
    std::thread(test, state).detach();
}
connection_test::~connection_test() { state->stop = true; }

connection_report connection_test::now() const {
    const std::scoped_lock lock(state->mutex);
    return state->report;
}

}

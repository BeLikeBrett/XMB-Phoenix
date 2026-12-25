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

/* The Internet Connection Test: address, Internet, UPnP, the NAT type, how long an
 * answer takes, and how fast data really comes in and goes out.
 *
 * The speed is measured against Cloudflare's public speed test
 * (speed.cloudflare.com), and only when somebody starts the test. PHOENIX_SPEED_SERVER,
 * PHOENIX_STUN_SERVERS and PHOENIX_UPNP_ADDRESS point it somewhere else, which is
 * how the tests run without the Internet. */
module;

#include <memory>
#include <string>

export module phoenix.connection_test;

export namespace sys {

enum class step { waiting, running, succeeded, failed };

struct connection_report {
    step address = step::waiting, internet = step::waiting, upnp = step::waiting, nat = step::waiting,
         ping = step::waiting, download = step::waiting, upload = step::waiting;
    bool portal = false;            // the network wants somebody to sign in first
    /* As the console counts: 1 is straight on the Internet, 2 is behind a router
     * that others can answer through, 3 is behind one that gives every
     * destination another port, so that two of those cannot reach each other. */
    int nat_type = 0;
    double ping_ms = 0.0;
    double download_mbps = 0.0, upload_mbps = 0.0;      // so far, then the result
    bool finished = false;
};

/* Starts at once, on threads of its own, and stops when this goes away. */
class connection_test {
    public:
        connection_test();
        ~connection_test();
        connection_test(const connection_test&) = delete;
        connection_test& operator=(const connection_test&) = delete;
        [[nodiscard]] connection_report now() const;
        struct shared;
    private:
        std::shared_ptr<shared> state;
};

}

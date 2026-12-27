/* XMB Phoenix — the one screen everything is on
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
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

#include <xcb/res.h>
#include <xcb/xcb.h>

module phoenix.stage;

import spdlog;

namespace stage {

namespace {

/*
 * gamescope groups windows by a number on each, STEAM_GAME, and shows the first
 * group of GAMESCOPECTRL_BASELAYER_APPID that has a window. The numbers are ours.
 */
constexpr std::uint32_t group_shell = 9001, group_game = 9002, group_steam = 9003, group_unseen = 9004;

template<typename T>
using reply = std::unique_ptr<T, decltype([](T* r) { std::free(r); })>;

struct display {
    std::mutex lock;
    xcb_connection_t* x = nullptr;
    xcb_window_t root = 0;
    std::map<std::string, xcb_atom_t, std::less<>> atoms;
    std::map<xcb_window_t, int> pids;

    display() {
        int number = 0;
        x = xcb_connect(nullptr, &number);
        if(xcb_connection_has_error(x)) {
            spdlog::error("Stage: no X display inside gamescope");
            return;
        }
        root = xcb_setup_roots_iterator(xcb_get_setup(x)).data->root;
    }
    ~display() { xcb_disconnect(x); }
    display(const display&) = delete;
    display& operator=(const display&) = delete;

    xcb_atom_t atom(std::string_view name) {
        if(const auto it = atoms.find(name); it != atoms.end()) {
            return it->second;
        }
        const reply<xcb_intern_atom_reply_t> r(xcb_intern_atom_reply(x,
            xcb_intern_atom(x, 0, static_cast<std::uint16_t>(name.size()), name.data()), nullptr));
        return r ? atoms.emplace(name, r->atom).first->second : XCB_ATOM_NONE;
    }
    std::string bytes(xcb_window_t w, std::string_view name) {
        const reply<xcb_get_property_reply_t> r(xcb_get_property_reply(x,
            xcb_get_property(x, 0, w, atom(name), XCB_GET_PROPERTY_TYPE_ANY, 0, 1024), nullptr));
        return r ? std::string(static_cast<const char*>(xcb_get_property_value(r.get())),
            static_cast<std::size_t>(xcb_get_property_value_length(r.get()))) : std::string{};
    }
    std::vector<std::uint32_t> numbers(xcb_window_t w, std::string_view name) {
        const auto raw = bytes(w, name);
        std::vector<std::uint32_t> out(raw.size()/4);
        std::memcpy(out.data(), raw.data(), out.size()*4);
        return out;
    }
    std::uint32_t number(xcb_window_t w, std::string_view name) {
        const auto all = numbers(w, name);
        return all.empty() ? 0 : all.front();
    }
    void put(xcb_window_t w, std::string_view name, const std::vector<std::uint32_t>& values) {
        xcb_change_property(x, XCB_PROP_MODE_REPLACE, w, atom(name), XCB_ATOM_CARDINAL, 32,
            static_cast<std::uint32_t>(values.size()), values.data());
        xcb_flush(x);
    }
    /* From the X server, which knows it from the connection. What a window says of
     * itself is a container's number for it, or missing. */
    int pid(xcb_window_t w) {
        if(const auto it = pids.find(w); it != pids.end()) {
            return it->second;
        }
        const xcb_res_client_id_spec_t spec{w, XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID};
        const reply<xcb_res_query_client_ids_reply_t> r(xcb_res_query_client_ids_reply(x,
            xcb_res_query_client_ids(x, 1, &spec), nullptr));
        int found = 0;
        if(r) {
            for(auto it = xcb_res_query_client_ids_ids_iterator(r.get()); it.rem; xcb_res_client_id_value_next(&it)) {
                if((it.data->spec.mask & XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID) && xcb_res_client_id_value_value_length(it.data) > 0) {
                    found = static_cast<int>(*xcb_res_client_id_value_value(it.data));
                }
            }
        }
        return pids[w] = found != 0 ? found : static_cast<int>(number(w, "_NET_WM_PID"));
    }

    struct seen : window { bool own_way = false; };     // a menu or a tooltip, placed by its program

    std::optional<seen> look(xcb_window_t w) {
        const reply<xcb_get_window_attributes_reply_t> a(xcb_get_window_attributes_reply(x, xcb_get_window_attributes(x, w), nullptr));
        if(!a || a->map_state != XCB_MAP_STATE_VIEWABLE || a->_class != XCB_WINDOW_CLASS_INPUT_OUTPUT) {
            return std::nullopt;
        }
        seen out;
        out.id = w;
        out.own_way = a->override_redirect != 0;
        const auto both = bytes(w, "WM_CLASS");     // "instance\0class\0"
        out.app = both.substr(std::min(both.size(), both.find('\0') + 1)).c_str();
        out.title = bytes(w, "_NET_WM_NAME");
        if(out.title.empty()) {
            out.title = bytes(w, "WM_NAME");
        }
        out.pid = pid(w);
        const bool steam = out.app == "steam" || out.app == "Steam" || out.app == "steamwebhelper";
        if(number(w, "STEAM_OVERLAY") != 0) {
            out.kind = kind::overlay;
        } else if(out.pid == shell || out.pid == ::getpid()) {
            out.kind = kind::shell;
        } else if(steam) {
            /* The property is what the client itself marks it with; the title is
             * translated, but keeps the name in most languages. */
            out.kind = number(w, "STEAM_BIGPICTURE") != 0 || out.title.find("Big Picture") != std::string::npos
                ? kind::big_picture : kind::steam;
        }
        return out;
    }
    std::vector<seen> all() {
        std::vector<seen> out;
        const reply<xcb_query_tree_reply_t> tree(xcb_query_tree_reply(x, xcb_query_tree(x, root), nullptr));
        if(tree) {
            const auto* w = xcb_query_tree_children(tree.get());
            for(int i = 0; i < xcb_query_tree_children_length(tree.get()); i++) {
                if(auto one = look(w[i])) {
                    out.push_back(std::move(*one));
                }
            }
        }
        return out;
    }

    std::vector<std::uint32_t> order() { return numbers(root, "GAMESCOPECTRL_BASELAYER_APPID"); }
    void show(std::uint32_t group) {
        auto now = order();
        std::erase(now, group);
        now.insert(now.begin(), group);
        if(std::ranges::find(now, group_shell) == now.end()) {
            now.push_back(group_shell);
        }
        put(root, "GAMESCOPECTRL_BASELAYER_APPID", now);
    }
    void sort(const seen& w) {
        const auto now = number(w.id, "STEAM_GAME");
        std::uint32_t group = group_game;
        switch(w.kind) {
            case kind::overlay: group = group_unseen; break;
            case kind::shell: group = group_shell; break;
            case kind::big_picture: group = group_steam; break;
            case kind::steam:
                /* Out of sight until somebody asks for it, except the menus and
                 * the keyboard Big Picture opens over itself. */
                group = w.own_way || now == group_steam ? group_steam : group_unseen;
                break;
            case kind::game: break;
        }
        if(now != group) {
            put(w.id, "STEAM_GAME", {group});
            /* A game started from the store takes its place. */
            if(group == group_game && !w.own_way && !order().empty() && order().front() == group_steam) {
                show(group_game);
            }
        }
    }

    int shell = 0;
};

display& screen() {
    /* Never taken down: when the display goes, Xlib calls exit() with the overlay's
     * thread still in here. */
    static auto& d = *new display;
    return d;
}

void keep_sorted() {
    display d;
    d.shell = ::getpid();
    if(d.root == 0) {
        return;
    }
    const auto listen = [&d](xcb_window_t w, std::uint32_t to) { xcb_change_window_attributes(d.x, w, XCB_CW_EVENT_MASK, &to); };
    listen(d.root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
    d.put(d.root, "GAMESCOPECTRL_BASELAYER_APPID", {group_shell});
    const auto turned_up = [&](xcb_window_t w) {
        listen(w, XCB_EVENT_MASK_PROPERTY_CHANGE);      // titles come late, and Steam has numbers of its own
        if(const auto seen = d.look(w)) {
            d.sort(*seen);
        }
    };
    for(const auto& w : d.all()) {
        turned_up(w.id);
    }
    xcb_flush(d.x);
    while(const reply<xcb_generic_event_t> e{xcb_wait_for_event(d.x)}) {
        switch(e->response_type & 0x7f) {
            case XCB_MAP_NOTIFY: turned_up(reinterpret_cast<const xcb_map_notify_event_t*>(e.get())->window); break;
            case XCB_DESTROY_NOTIFY: d.pids.erase(reinterpret_cast<const xcb_destroy_notify_event_t*>(e.get())->window); break;
            case XCB_PROPERTY_NOTIFY: {
                const auto* p = reinterpret_cast<const xcb_property_notify_event_t*>(e.get());
                if(p->atom == d.atom("_NET_WM_NAME") || p->atom == d.atom("STEAM_GAME") || p->atom == d.atom("STEAM_BIGPICTURE")
                    || p->atom == d.atom("STEAM_OVERLAY"))
                {
                    if(const auto seen = d.look(p->window)) {
                        d.sort(*seen);
                    }
                }
                break;
            }
            default: break;
        }
        xcb_flush(d.x);
    }
}

}

bool inside() {
    static const bool yes = std::getenv("GAMESCOPE_WAYLAND_DISPLAY") && std::getenv("DISPLAY") && std::getenv("PHOENIX_STAGE");
    return yes;
}

void open() {
    if(inside()) {
        std::thread(keep_sorted).detach();
    }
}

std::optional<std::vector<window>> windows() {
    if(!inside()) {
        return std::nullopt;
    }
    auto& d = screen();
    std::scoped_lock l(d.lock);
    const auto front = d.number(d.root, "GAMESCOPE_FOCUSED_WINDOW");
    std::vector<window> out;
    for(auto& w : d.all()) {
        if(w.kind != kind::overlay && !w.own_way) {
            w.focused = w.id == front;
            /* The overlay is another process than the shell. */
            if(d.number(w.id, "STEAM_GAME") == group_shell) { w.kind = kind::shell; }
            out.push_back(std::move(w));
        }
    }
    return out;
}

bool focus(const window& w) {
    if(!inside()) {
        return false;
    }
    auto& d = screen();
    std::scoped_lock l(d.lock);
    const auto group = w.kind == kind::shell ? group_shell : w.kind == kind::game ? group_game : group_steam;
    if(d.number(w.id, "STEAM_GAME") != group) {
        d.put(w.id, "STEAM_GAME", {group});
    }
    d.show(group);
    return true;
}

bool focus_self() {
    if(!inside()) {
        return false;
    }
    auto& d = screen();
    std::scoped_lock l(d.lock);
    d.show(group_shell);
    return true;
}

bool close(const window& w) {
    if(!inside()) {
        return false;
    }
    auto& d = screen();
    std::scoped_lock l(d.lock);
    xcb_client_message_event_t e{};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = w.id;
    e.type = d.atom("WM_PROTOCOLS");
    e.data.data32[0] = d.atom("WM_DELETE_WINDOW");
    e.data.data32[1] = XCB_CURRENT_TIME;
    std::array<char, 32> raw{};
    std::memcpy(raw.data(), &e, sizeof(e));
    xcb_send_event(d.x, 0, w.id, XCB_EVENT_MASK_NO_EVENT, raw.data());
    xcb_flush(d.x);
    return true;
}

/*
 * Double-fork so the program never becomes a zombie child of the shell: the
 * intermediate process exits immediately and init adopts the grandchild. The
 * grandchild also gets its own session, so signalling the shell never signals
 * the game and vice versa.
 */
bool start(const std::vector<std::string>& args, const std::vector<std::string>& extra_env) {
    if(args.empty() || args.front().empty()) {
        return false;
    }

    pid_t first = ::fork();
    if(first < 0) {
        spdlog::error("Could not start {}: {}", args.front(), std::strerror(errno));
        return false;
    }

    if(first == 0) {
        if(::fork() == 0) {
            ::setsid();

            for(const auto& entry : extra_env) {
                auto eq = entry.find('=');
                if(eq != std::string::npos) {
                    ::setenv(entry.substr(0, eq).c_str(), entry.substr(eq + 1).c_str(), 1);
                }
            }

            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for(const auto& arg : args) {
                argv.push_back(const_cast<char*>(arg.c_str()));
            }
            argv.push_back(nullptr);

            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }
        ::_exit(0);
    }

    /* Reap the intermediate immediately so it does not linger as a zombie. */
    int status = 0;
    ::waitpid(first, &status, 0);
    return true;
}

}

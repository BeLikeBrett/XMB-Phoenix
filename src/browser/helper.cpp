/* XMB Phoenix — the web browser process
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

/*
 * Chromium, drawing into memory instead of a window.
 *
 * It runs beside the shell rather than inside it, so a page that crashes or eats
 * the machine costs the page and not the shell, and so the shell does not carry
 * a browser around while nobody is browsing. What is on screen besides the page
 * itself (the title bar, the menu, the pointer) is the shell's own drawing.
 *
 * Started by the shell with a socket on fd 3 and the picture's memory on fd 4.
 * Both ends speak one JSON object per packet.
 */

#include "shared.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <functional>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_cookie.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/base/cef_callback.h"

using json = nlohmann::json;
namespace ipc = browser_ipc;

namespace {

constexpr int socket_fd = 3;
constexpr int memory_fd = 4;

void say(const json& message) {
    /* Page titles and the like can hold anything; never throw over it. */
    const auto text = message.dump(-1, ' ', false, json::error_handler_t::replace);
    ::send(socket_fd, text.data(), text.size(), MSG_NOSIGNAL);
}

/* ---- in the page's own process ---------------------------------------------- */

/* What the pointer jumps between when the d-pad is used, and what counts as a
 * place to type. */
constexpr const char* page_helpers = R"js(
(() => {
  const S = 'a[href],button,input:not([type=hidden]),select,textarea,summary,label[for],video,' +
    '[onclick],[role=button],[role=link],[role=tab],[role=menuitem],[role=option],[role=checkbox],' +
    '[role=radio],[role=switch],[role=textbox],[role=combobox],[contenteditable=""],[contenteditable=true],[tabindex]:not([tabindex="-1"])';
  const all = (root, out) => {
    for (const e of root.querySelectorAll(S)) out.push(e);
    for (const e of root.querySelectorAll('*')) if (e.shadowRoot) all(e.shadowRoot, out);
    return out;
  };
  const hit = (x, y) => {
    let e = document.elementFromPoint(x, y);
    while (e && e.shadowRoot) { const n = e.shadowRoot.elementFromPoint(x, y); if (!n || n === e) break; e = n; }
    return e;
  };
  const within = (a, b) => { for (let n = b; n; n = n.parentNode || n.host) if (n === a) return true; return false; };
  const next = (px, py, dx, dy) => {
    const W = innerWidth, H = innerHeight; let best = null, score = 1e9;
    for (const e of all(document, [])) {
      let r = null;
      for (const q of e.getClientRects()) if (q.width > 2 && q.height > 2) { r = q; break; }
      if (!r) continue;
      const l = Math.max(r.left, 0), t = Math.max(r.top, 0), rr = Math.min(r.right, W), b = Math.min(r.bottom, H);
      if (rr - l < 3 || b - t < 3) continue;
      if (px >= l && px <= rr && py >= t && py <= b) { if (rr - l < W*0.8 || b - t < H*0.5) continue; }
      const cx = Math.min(l + (rr - l)/2, l + 160), cy = (t + b)/2;
      const vx = cx - px, vy = cy - py;
      const along = vx*dx + vy*dy;
      if (along < 4) continue;
      /* Distance off the line is measured to the nearest edge: a wide row
       * straight below is straight below wherever the pointer is on it. */
      const ox = dx ? 0 : Math.max(l - px, px - rr, 0), oy = dy ? 0 : Math.max(t - py, py - b, 0);
      const s = along + 2.6*(ox + oy);
      if (s < score) {
        const h = hit(cx, cy);
        if (!h || !(within(e, h) || within(h, e))) continue;
        score = s; best = [dy && px > l && px < rr ? Math.min(Math.max(px, l + 4), rr - 4) : cx, cy];
      }
    }
    return best;
  };
  const field = (x, y, check) => {
    let e = document.activeElement;
    while (e && e.shadowRoot && e.shadowRoot.activeElement) e = e.shadowRoot.activeElement;
    if (!e) return null;
    const input = e.tagName === 'INPUT', area = e.tagName === 'TEXTAREA', edit = e.isContentEditable;
    if (!(input || area || edit)) return null;
    const type = input ? e.type : '';
    if (input && !['text','search','url','email','tel','password','number',''].includes(type)) return null;
    if (e.readOnly || e.disabled) return null;
    if (check) { const h = hit(x, y); if (!h || !(within(e, h) || within(h, e) || (h.closest('label') && h.closest('label').control === e))) return null; }
    const secret = type === 'password';
    const label = e.getAttribute('aria-label') || (e.labels && e.labels[0] && e.labels[0].innerText) || e.placeholder || e.title || '';
    const boxes = e.form ? [...e.form.elements].filter(n => n.tagName === 'INPUT' && ['text','search','url','email','tel','password'].includes(n.type) && n.getClientRects().length) : [];
    const search = type === 'search' || ['searchbox','combobox'].includes(e.getAttribute('role')) || ['search','go'].includes(e.enterKeyHint) || (input && boxes.length === 1 && !secret && type !== 'email');
    return {value: secret ? '' : String(edit ? e.innerText : e.value).slice(0, 4000), secret, multi: area || edit, enter: search, label: label.trim().slice(0, 60)};
  };
  /* The column of text or the picture under the pointer, for the zoom. */
  const block = (x, y) => {
    let e = hit(x, y); if (!e) return null;
    let r = e.getBoundingClientRect();
    while (e.parentElement && (r.width < innerWidth*0.22 || getComputedStyle(e).display.startsWith('inline'))) {
      const p = e.parentElement.getBoundingClientRect(); if (p.width > innerWidth*0.8) break; e = e.parentElement; r = p;
    }
    return [r.left, r.width];
  };
  return {next, field, block};
})()
)js";

class page_app : public CefRenderProcessHandler {
public:
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, CefProcessId,
        CefRefPtr<CefProcessMessage> message) override
    {
        if(message->GetName() != "eval") {
            return false;
        }
        const auto args = message->GetArgumentList();
        const auto context = frame->GetV8Context();
        std::string answer = "null";
        if(context && context->Enter()) {
            const std::string code = std::string("(()=>{const X=") + page_helpers + ";return JSON.stringify("
                + args->GetString(1).ToString() + ")})()";
            CefRefPtr<CefV8Value> value;
            CefRefPtr<CefV8Exception> error;
            if(context->Eval(code, "", 0, value, error) && value && value->IsString()) {
                answer = value->GetStringValue();
            }
            context->Exit();
        }
        auto reply = CefProcessMessage::Create("answer");
        reply->GetArgumentList()->SetInt(0, args->GetInt(0));
        reply->GetArgumentList()->SetString(1, answer);
        frame->SendProcessMessage(PID_BROWSER, reply);
        return true;
    }
private:
    IMPLEMENT_REFCOUNTING(page_app);
};

/* ---- in the browser process --------------------------------------------------- */

struct tab {
    int id = 0;
    CefRefPtr<CefBrowser> browser;
    std::string title, url;
    bool loading = false, back = false, forward = false, secure = false;
    double zoom = 1.0;
};

class host;
host* self = nullptr;

class host : public CefClient, public CefRenderHandler, public CefLifeSpanHandler, public CefDisplayHandler,
    public CefLoadHandler, public CefDownloadHandler, public CefJSDialogHandler, public CefContextMenuHandler,
    public CefDialogHandler, public CefRequestHandler
{
public:
    explicit host(void* memory) : memory(memory), head(static_cast<ipc::header*>(memory)),
        width(static_cast<int>(head->width)), height(static_cast<int>(head->height)),
        base(ipc::frame_bytes(width, height), 255) { self = this; }

    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
    CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return this; }
    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
    CefRefPtr<CefDialogHandler> GetDialogHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }

    /* -- picture -- */

    float scale() const { return static_cast<float>(width)/static_cast<float>(page_width); }
    int page_height() const { return static_cast<int>(static_cast<float>(height)/scale() + 0.5f); }

    void GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) override { rect.Set(0, 0, page_width, page_height()); }
    bool GetScreenInfo(CefRefPtr<CefBrowser>, CefScreenInfo& info) override {
        info.device_scale_factor = scale();
        info.depth = 24;
        info.depth_per_component = 8;
        info.is_monochrome = false;
        info.rect = {0, 0, page_width, page_height()};
        info.available_rect = info.rect;
        return true;
    }

    void OnPopupShow(CefRefPtr<CefBrowser> browser, bool show) override {
        if(!is_active(browser)) {
            return;
        }
        popup = show;
        if(!show) {
            popup_pixels.clear();
            publish();
        }
        state();
    }
    void OnPopupSize(CefRefPtr<CefBrowser>, const CefRect& rect) override { popup_rect = rect; }

    void OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList& dirty,
        const void* buffer, int w, int h) override
    {
        const auto* pixels = static_cast<const std::uint8_t*>(buffer);
        if(overview && type == PET_VIEW) {
            draw_thumb(browser, pixels, w, h);
        }
        if(!is_active(browser)) {
            return;
        }
        if(type == PET_POPUP) {
            popup_pixels.assign(pixels, pixels + static_cast<std::size_t>(w)*h*4);
            popup_w = w;
            popup_h = h;
        } else {
            const int cw = std::min(w, width), ch = std::min(h, height);
            for(const auto& r : dirty) {
                const int x0 = std::clamp(r.x, 0, cw), x1 = std::clamp(r.x + r.width, 0, cw);
                for(int y = std::clamp(r.y, 0, ch); y < std::clamp(r.y + r.height, 0, ch); y++) {
                    std::memcpy(&base[(static_cast<std::size_t>(y)*width + x0)*4],
                        pixels + (static_cast<std::size_t>(y)*w + x0)*4, static_cast<std::size_t>(x1 - x0)*4);
                }
            }
        }
        publish();
    }

    /* -- windows -- */

    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&, const CefString&,
        WindowOpenDisposition, bool, const CefPopupFeatures&, CefWindowInfo& info, CefRefPtr<CefClient>& client,
        CefBrowserSettings& settings, CefRefPtr<CefDictionaryValue>&, bool*) override
    {
        if(tabs.size() >= ipc::max_tabs) {
            say({{"t", "full"}});
            return true;
        }
        /* Kept as a real popup and not opened afresh, so that a page can still
         * talk to the one it opened: signing in with another site needs it. */
        info.SetAsWindowless(0);
        settings = browser_settings();
        client = this;
        return false;
    }
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override {
        tabs.push_back({.id = browser->GetIdentifier(), .browser = browser});
        /* The scale asked for at birth is not taken up until it is told again. */
        browser->GetHost()->NotifyScreenInfoChanged();
        browser->GetHost()->WasResized();
        activate(tabs.size() - 1);
    }
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override {
        const auto it = find(browser);
        if(it == tabs.end()) {
            return;
        }
        const auto index = static_cast<std::size_t>(it - tabs.begin());
        tabs.erase(it);
        if(tabs.empty()) {
            say({{"t", "closed"}});
            CefQuitMessageLoop();
            return;
        }
        if(!quitting) {
            activate(index < active ? active - 1 : std::min(active, tabs.size() - 1));
        }
    }

    /* -- what it says about itself -- */

    void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString& url) override {
        if(const auto it = find(browser); it != tabs.end() && frame->IsMain()) {
            it->url = url;
            it->zoom = 1.0;
            state();
        }
    }
    void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) override {
        if(const auto it = find(browser); it != tabs.end()) {
            it->title = title;
            state();
            if(it->url.starts_with("http")) {
                say({{"t", "visited"}, {"url", it->url}, {"title", it->title}});
            }
        }
    }
    void OnFullscreenModeChange(CefRefPtr<CefBrowser> browser, bool on) override {
        if(is_active(browser)) {
            fullscreen = on;
            state();
        }
    }
    void OnStatusMessage(CefRefPtr<CefBrowser> browser, const CefString& value) override {
        if(is_active(browser)) {
            say({{"t", "status"}, {"text", value.ToString()}});
        }
    }
    bool OnCursorChange(CefRefPtr<CefBrowser> browser, CefCursorHandle, cef_cursor_type_t type,
        const CefCursorInfo&) override
    {
        if(is_active(browser)) {
            say({{"t", "cursor"}, {"kind", type == CT_HAND ? "link" : type == CT_IBEAM ? "text" : type == CT_NONE ? "none" : ""}});
        }
        return true;
    }
    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool loading, bool back, bool forward) override {
        if(const auto it = find(browser); it != tabs.end()) {
            it->loading = loading;
            it->back = back;
            it->forward = forward;
            const auto entry = browser->GetHost()->GetVisibleNavigationEntry();
            const auto ssl = entry && entry->IsValid() ? entry->GetSSLStatus() : nullptr;
            it->secure = ssl && ssl->IsSecureConnection() && !ssl->GetCertStatus();
            state();
        }
    }
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode code,
        const CefString& text, const CefString& url) override
    {
        if(code != ERR_ABORTED && frame->IsMain() && find(browser) != tabs.end()) {
            say({{"t", "error"}, {"code", static_cast<int>(code)}, {"text", text.ToString()}, {"url", url.ToString()},
                {"certificate", code <= ERR_CERT_COMMON_NAME_INVALID && code > ERR_CERT_END}});
        }
    }
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus, int, const CefString&) override {
        if(is_active(browser)) {
            say({{"t", "error"}, {"code", 0}, {"text", "crashed"}, {"url", ""}, {"certificate", false}});
        }
    }

    /* -- downloads: to the usual folder, never over an existing file -- */

    bool OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem>, const CefString& suggested,
        CefRefPtr<CefBeforeDownloadCallback> callback) override
    {
        namespace fs = std::filesystem;
        const char* where = std::getenv("PHOENIX_DOWNLOADS");
        const fs::path dir = where ? where : ".";
        auto name = fs::path(suggested.ToString()).filename().string();
        while(name.starts_with('.')) {
            name.erase(0, 1);
        }
        if(name.empty()) {
            name = "download";
        }
        std::error_code ec;
        fs::create_directories(dir, ec);
        auto path = dir/name;
        for(int n = 1; fs::exists(path, ec) || fs::exists(path.string() + ".crdownload", ec); n++) {
            path = dir/(fs::path(name).stem().string() + " (" + std::to_string(n) + ")" + fs::path(name).extension().string());
        }
        callback->Continue(path.string(), false);
        return true;
    }
    void OnDownloadUpdated(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item,
        CefRefPtr<CefDownloadItemCallback> callback) override
    {
        const int id = static_cast<int>(item->GetId());
        const bool over = item->IsComplete() || item->IsCanceled() || item->IsInterrupted();
        if(over) {
            downloads.erase(id);
        } else {
            downloads[id] = callback;
        }
        say({{"t", "download"}, {"id", id}, {"path", item->GetFullPath().ToString()}, {"percent", item->GetPercentComplete()},
            {"done", item->IsComplete()}, {"failed", item->IsCanceled() || item->IsInterrupted()}});
    }

    /* -- questions -- */

    bool OnJSDialog(CefRefPtr<CefBrowser>, const CefString& origin, JSDialogType type, const CefString& message,
        const CefString& prompt, CefRefPtr<CefJSDialogCallback> callback, bool&) override
    {
        dialog = callback;
        say({{"t", "dialog"}, {"kind", type == JSDIALOGTYPE_ALERT ? "alert" : type == JSDIALOGTYPE_CONFIRM ? "confirm" : "prompt"},
            {"origin", origin.ToString()}, {"text", message.ToString()}, {"value", prompt.ToString()}});
        return true;
    }
    bool OnBeforeUnloadDialog(CefRefPtr<CefBrowser>, const CefString&, bool, CefRefPtr<CefJSDialogCallback> callback) override {
        callback->Continue(true, "");
        return true;
    }
    void OnResetDialogState(CefRefPtr<CefBrowser>) override { dialog = nullptr; }
    void OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams>,
        CefRefPtr<CefMenuModel> model) override { model->Clear(); }
    bool OnFileDialog(CefRefPtr<CefBrowser>, FileDialogMode, const CefString&, const CefString&,
        const std::vector<CefString>&, const std::vector<CefString>&, const std::vector<CefString>&,
        CefRefPtr<CefFileDialogCallback> callback) override
    {
        callback->Cancel();
        say({{"t", "nofiles"}});
        return true;
    }

    bool OnProcessMessageReceived(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, CefProcessId,
        CefRefPtr<CefProcessMessage> message) override
    {
        if(message->GetName() != "answer") {
            return false;
        }
        const auto it = waiting.find(message->GetArgumentList()->GetInt(0));
        if(it == waiting.end()) {
            return true;
        }
        const auto then = std::move(it->second);
        waiting.erase(it);
        /* It comes from a process that runs a stranger's code. */
        then(json::parse(message->GetArgumentList()->GetString(1).ToString(), nullptr, false));
        return true;
    }

    /* -- orders from the shell -- */

    static CefBrowserSettings browser_settings() {
        CefBrowserSettings s;
        s.windowless_frame_rate = 60;
        s.background_color = CefColorSetARGB(255, 255, 255, 255);
        return s;
    }

    void open(const std::string& url) {
        if(tabs.size() >= ipc::max_tabs) {
            say({{"t", "full"}});
            return;
        }
        CefWindowInfo info;
        info.SetAsWindowless(0);
        CefBrowserHost::CreateBrowser(info, this, url, browser_settings(), nullptr, nullptr);
    }

    void quit() {
        if(quitting) {
            return;
        }
        quitting = true;
        if(tabs.empty()) {
            CefQuitMessageLoop();
            return;
        }
        for(auto copy = tabs; auto& t : copy) {
            t.browser->GetHost()->CloseBrowser(true);
        }
    }

    void order(std::string text) {
        const auto m = json::parse(text, nullptr, false);
        if(!m.is_object()) {
            return;
        }
        const auto what = m.value("c", "");
        if(what == "quit") {
            quit();
            return;
        }
        if(what == "open") {
            open(m.value("url", "about:blank"));
            return;
        }
        if(what == "size") {
            page_width = std::clamp(m.value("w", 1280), 640, 3840);
            for(auto& t : tabs) {
                t.browser->GetHost()->NotifyScreenInfoChanged();
                t.browser->GetHost()->WasResized();
            }
            return;
        }
        if(what == "clear") {
            clear(m.value("what", ""));
            return;
        }
        if(what == "stopdownload") {
            for(auto& [id, d] : downloads) {
                d->Cancel();
            }
            return;
        }
        if(tabs.empty()) {
            return;
        }
        auto& t = tabs[active];
        auto h = t.browser->GetHost();
        const auto event = [&] {
            CefMouseEvent e;
            e.x = static_cast<int>(m.value("x", 0.5)*page_width);
            e.y = static_cast<int>(m.value("y", 0.5)*page_height());
            e.modifiers = m.value("mod", 0u) | (held ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0);
            return e;
        };
        if(what == "move") {
            h->SendMouseMoveEvent(event(), false);
        } else if(what == "button") {
            const auto e = event();
            const bool down = m.value("down", false);
            const int which = m.value("b", 0);
            if(which == 0) {
                held = down;
            }
            h->SendMouseClickEvent(e, which == 1 ? MBT_MIDDLE : which == 2 ? MBT_RIGHT : MBT_LEFT, !down, m.value("n", 1));
            if(!down && m.value("pad", false)) {
                ask_field(e.x, e.y);
            }
        } else if(what == "wheel") {
            auto e = event();
            e.modifiers |= EVENTFLAG_PRECISION_SCROLLING_DELTA;
            h->SendMouseWheelEvent(e, m.value("dx", 0), m.value("dy", 0));
        } else if(what == "key") {
            key(h, m.value("vk", 0), m.value("mod", 0u), m.value("down", true));
        } else if(what == "text") {
            for(const char16_t c : CefString(m.value("s", "")).ToString16()) {
                CefKeyEvent k;
                k.type = KEYEVENT_CHAR;
                k.character = k.unmodified_character = c;
                k.windows_key_code = c;
                h->SendKeyEvent(k);
            }
        } else if(what == "fill") {
            fill(t.browser, m.value("s", ""), m.value("enter", false));
        } else if(what == "step") {
            const double x = m.value("x", 0.5)*page_width, y = m.value("y", 0.5)*page_height();
            const int dx = m.value("dx", 0), dy = m.value("dy", 0);
            ask(t.browser->GetMainFrame(), "X.next(" + std::to_string(x) + "," + std::to_string(y) + ","
                + std::to_string(dx) + "," + std::to_string(dy) + ")", [this, dx, dy](const json& a) {
                    if(a.is_array() && a.size() == 2 && a[0].is_number() && a[1].is_number()) {
                        say({{"t", "step"}, {"x", a[0].get<double>()/page_width}, {"y", a[1].get<double>()/page_height()}});
                    } else {
                        say({{"t", "step"}, {"dx", dx}, {"dy", dy}});
                    }
                });
        } else if(what == "back") {
            t.browser->GoBack();
        } else if(what == "forward") {
            t.browser->GoForward();
        } else if(what == "reload") {
            t.browser->Reload();
        } else if(what == "stop") {
            t.browser->StopLoad();
        } else if(what == "load") {
            t.browser->GetMainFrame()->LoadURL(m.value("url", "about:blank"));
        } else if(what == "tab") {
            const auto i = m.value("i", 0);
            if(i >= 0 && static_cast<std::size_t>(i) < tabs.size()) {
                activate(static_cast<std::size_t>(i));
            }
        } else if(what == "close") {
            h->CloseBrowser(true);
        } else if(what == "closeothers") {
            for(auto copy = tabs; auto& o : copy) {
                if(o.id != t.id) {
                    o.browser->GetHost()->CloseBrowser(true);
                }
            }
        } else if(what == "overview") {
            overview = m.value("on", false);
            show_tabs();
        } else if(what == "zoom") {
            zoom(t, m.value("x", 0.5), m.value("y", 0.5), m.value("by", 0.0));
        } else if(what == "chars") {
            h->SetZoomLevel(m.value("level", 0.0));
        } else if(what == "unfull") {
            h->ExitFullscreen(true);
        } else if(what == "sound") {
            for(auto& each : tabs) {
                each.browser->GetHost()->SetAudioMuted(!m.value("on", true));
            }
        } else if(what == "copy") {
            t.browser->GetFocusedFrame()->Copy();
        } else if(what == "dialog" && dialog) {
            const auto answered = dialog;
            dialog = nullptr;
            answered->Continue(m.value("ok", false), m.value("s", ""));
        }
    }

private:
    std::vector<tab>::iterator find(const CefRefPtr<CefBrowser>& browser) {
        return std::ranges::find_if(tabs, [&](const tab& t) { return t.id == browser->GetIdentifier(); });
    }
    bool is_active(const CefRefPtr<CefBrowser>& browser) {
        return active < tabs.size() && tabs[active].id == browser->GetIdentifier();
    }

    void activate(std::size_t index) {
        active = std::min(index, tabs.size() - 1);
        popup = false;
        popup_pixels.clear();
        fullscreen = false;
        held = false;
        std::ranges::fill(base, 255);
        show_tabs();
        state();
    }
    void show_tabs() {
        for(std::size_t i = 0; i < tabs.size(); i++) {
            auto h = tabs[i].browser->GetHost();
            h->WasHidden(i != active && !overview);
            h->SetFocus(i == active);
            h->SetWindowlessFrameRate(i == active ? 60 : 10);
            if(i == active || overview) {
                h->Invalidate(PET_VIEW);
            }
        }
    }

    void state() {
        json list = json::array();
        for(const auto& t : tabs) {
            list.push_back({{"id", t.id}, {"title", t.title}, {"url", t.url}, {"loading", t.loading},
                {"back", t.back}, {"forward", t.forward}, {"secure", t.secure}, {"zoom", t.zoom}});
        }
        say({{"t", "state"}, {"tabs", list}, {"active", active}, {"popup", popup}, {"fullscreen", fullscreen}});
    }

    /* The page, with an open drop-down list over it, as the newest picture. */
    void publish() {
        auto* out = ipc::frame(memory, width, height, back);
        std::memcpy(out, base.data(), base.size());
        if(popup && !popup_pixels.empty()) {
            const int px = static_cast<int>(static_cast<float>(popup_rect.x)*scale());
            const int py = static_cast<int>(static_cast<float>(popup_rect.y)*scale());
            const int x0 = std::max(px, 0), x1 = std::min(px + popup_w, width);
            for(int y = std::max(py, 0); x1 > x0 && y < std::min(py + popup_h, height); y++) {
                std::memcpy(out + (static_cast<std::size_t>(y)*width + x0)*4,
                    &popup_pixels[(static_cast<std::size_t>(y - py)*popup_w + (x0 - px))*4], static_cast<std::size_t>(x1 - x0)*4);
            }
        }
        back = head->middle.exchange(back | ipc::fresh, std::memory_order_acq_rel) & 3;
    }

    void draw_thumb(const CefRefPtr<CefBrowser>& browser, const std::uint8_t* pixels, int w, int h) {
        const auto it = find(browser);
        const auto slot = static_cast<unsigned>(it - tabs.begin());
        if(it == tabs.end() || slot >= ipc::max_tabs || w < 8 || h < 8) {
            return;
        }
        auto* out = ipc::thumb(memory, width, height, slot);
        for(int y = 0; y < ipc::thumb_height; y++) {
            for(int x = 0; x < ipc::thumb_width; x++) {
                /* Sixteen taps over the area one small pixel stands for. */
                unsigned sum[3]{};
                for(int k = 0; k < 16; k++) {
                    const auto sx = static_cast<std::size_t>((static_cast<long>(x)*4 + k % 4)*w/(ipc::thumb_width*4));
                    const auto sy = static_cast<std::size_t>((static_cast<long>(y)*4 + k / 4)*h/(ipc::thumb_height*4));
                    const auto* p = pixels + (sy*w + sx)*4;
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                }
                auto* q = out + (static_cast<std::size_t>(y)*ipc::thumb_width + x)*4;
                q[0] = static_cast<std::uint8_t>(sum[0]/16);
                q[1] = static_cast<std::uint8_t>(sum[1]/16);
                q[2] = static_cast<std::uint8_t>(sum[2]/16);
                q[3] = 255;
            }
        }
        head->thumb_serial[slot].fetch_add(1, std::memory_order_release);
    }

    void ask(CefRefPtr<CefFrame> frame, const std::string& code, std::function<void(const json&)> then) {
        if(!frame) {
            return;
        }
        if(waiting.size() > 64) {
            waiting.clear();    // pages that went away without answering
        }
        const int id = ++last_question;
        waiting[id] = std::move(then);
        auto message = CefProcessMessage::Create("eval");
        message->GetArgumentList()->SetInt(0, id);
        message->GetArgumentList()->SetString(1, code);
        frame->SendProcessMessage(PID_RENDERER, message);
    }

    /* After a press of X: was that a place to type? Asked a moment later, once the
     * page has had the click. */
    void ask_field(int x, int y) {
        CefPostDelayedTask(TID_UI, base::BindOnce([](int x, int y) {
            if(!self || self->tabs.empty()) {
                return;
            }
            auto browser = self->tabs[self->active].browser;
            auto frame = browser->GetFocusedFrame();
            if(!frame) {
                return;
            }
            self->ask(frame, "X.field(" + std::to_string(x) + "," + std::to_string(y) + ","
                + (frame->IsMain() ? "true" : "false") + ")", [](const json& a) {
                    if(a.is_object()) {
                        json out = a;
                        out["t"] = "field";
                        say(out);
                    }
                });
        }, x, y), 90);
    }

    static void key(CefRefPtr<CefBrowserHost> h, int vk, std::uint32_t mod, bool down) {
        CefKeyEvent k;
        k.windows_key_code = vk;
        k.modifiers = mod;
        k.type = down ? KEYEVENT_RAWKEYDOWN : KEYEVENT_KEYUP;
        h->SendKeyEvent(k);
        if(down && vk == 0x0D) {
            k.type = KEYEVENT_CHAR;
            k.character = k.unmodified_character = '\r';
            h->SendKeyEvent(k);
        }
    }

    void fill(CefRefPtr<CefBrowser> browser, const std::string& text, bool enter) {
        auto h = browser->GetHost();
        h->SetFocus(true);
        if(const auto frame = browser->GetFocusedFrame()) {
            frame->SelectAll();
            if(text.empty()) {
                frame->Delete();
            }
        }
        if(!text.empty()) {
            h->ImeCommitText(text, CefRange::InvalidRange(), 0);
        }
        if(enter) {
            CefPostDelayedTask(TID_UI, base::BindOnce([](CefRefPtr<CefBrowserHost> h) {
                key(h, 0x0D, 0, true);
                key(h, 0x0D, 0, false);
            }, h), 60);
        }
    }

    /* Chromium's own pinch, so text stays sharp and nothing on the page moves. */
    void pinch(tab& t, double x, double y, double factor) {
        const double to = std::clamp(t.zoom*factor, 1.0, 5.0);
        factor = to/t.zoom;
        if(std::abs(factor - 1.0) < 0.01) {
            return;
        }
        t.zoom = to;
        auto params = CefDictionaryValue::Create();
        params->SetDouble("x", x);
        params->SetDouble("y", y);
        params->SetDouble("scaleFactor", factor);
        params->SetInt("relativeSpeed", 2400);
        t.browser->GetHost()->ExecuteDevToolsMethod(0, "Input.synthesizePinchGesture", params);
        state();
    }
    void zoom(tab& t, double nx, double ny, double by) {
        const double x = nx*page_width, y = ny*page_height();
        if(by > 0.0) {
            pinch(t, x, y, by);
        } else if(t.zoom > 1.01) {
            pinch(t, x, y, 0.01);
        } else {
            ask(t.browser->GetMainFrame(), "X.block(" + std::to_string(x) + "," + std::to_string(y) + ")",
                [this, x, y](const json& a) {
                    double factor = 2.0;
                    if(a.is_array() && a.size() == 2 && a[1].is_number() && a[1].get<double>() > 20.0) {
                        factor = std::clamp(page_width*0.94/a[1].get<double>(), 1.25, 3.0);
                    }
                    if(!tabs.empty()) {
                        pinch(tabs[active], x, y, factor);
                    }
                });
        }
    }

    void clear(const std::string& what) {
        if(what == "cookies") {
            CefCookieManager::GetGlobalManager(nullptr)->DeleteCookies("", "", nullptr);
        } else if(what == "cache" && !tabs.empty()) {
            tabs[active].browser->GetHost()->ExecuteDevToolsMethod(0, "Network.clearBrowserCache", nullptr);
        }
    }

    void* memory;
    ipc::header* head;
    int width, height;
    int page_width = 1280;
    std::vector<std::uint8_t> base;
    unsigned back = 0;

    std::vector<tab> tabs;
    std::size_t active = 0;
    bool overview = false, popup = false, fullscreen = false, held = false, quitting = false;
    CefRect popup_rect;
    std::vector<std::uint8_t> popup_pixels;
    int popup_w = 0, popup_h = 0;
    std::map<int, std::function<void(const json&)>> waiting;
    int last_question = 0;
    std::map<int, CefRefPtr<CefDownloadItemCallback>> downloads;
    CefRefPtr<CefJSDialogCallback> dialog;

    IMPLEMENT_REFCOUNTING(host);
};

class app : public CefApp, public CefBrowserProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return page; }

    void OnBeforeCommandLineProcessing(const CefString& type, CefRefPtr<CefCommandLine> line) override {
        if(!type.empty()) {
            return;
        }
        /* Nothing of the browser's should put a window or a question on the
         * desktop behind the shell: no wallet prompt, no screen of its own. */
        line->AppendSwitchWithValue("password-store", "basic");
        /* No display needed, and the only one of the back ends that both draws on the
         * graphics card and takes our scale: under Wayland it is asked for and
         * then ignored (CEF 158). */
        if(!line->HasSwitch("ozone-platform")) {
            line->AppendSwitchWithValue("ozone-platform", "headless");
        }
        line->AppendSwitch("no-first-run");
        line->AppendSwitch("disable-background-mode");
        const char* flags = std::getenv("PHOENIX_BROWSER_MUTE");
        if(flags) {
            line->AppendSwitch("mute-audio");
        }
    }
    void OnContextInitialized() override { say({{"t", "ready"}}); }

private:
    CefRefPtr<page_app> page = new page_app;
    IMPLEMENT_REFCOUNTING(app);
};

void take_orders() {
    std::vector<char> buffer(1 << 20);
    for(;;) {
        const ssize_t n = ::recv(socket_fd, buffer.data(), buffer.size(), 0);
        if(n < 0 && errno == EINTR) {
            continue;
        }
        const std::string text = n > 0 ? std::string(buffer.data(), static_cast<std::size_t>(n)) : R"({"c":"quit"})";
        CefPostTask(TID_UI, base::BindOnce([](std::string text) {
            if(self) {
                self->order(std::move(text));
            }
        }, text));
        if(n <= 0) {
            return;             // the shell has gone, and so should we
        }
    }
}

}

/* Chromium gives its child processes a new stack guard after main has begun, so
 * main must not be checking the old one when it returns. */
__attribute__((no_stack_protector)) int main(int argc, char** argv) {
    CefMainArgs args(argc, argv);
    CefRefPtr<app> application(new app);
    if(const int code = CefExecuteProcess(args, application, nullptr); code >= 0) {
        return code;            // one of Chromium's own child processes
    }

    struct stat info{};
    if(::fstat(memory_fd, &info) != 0 || info.st_size < static_cast<off_t>(ipc::header_bytes)) {
        std::fputs("xmb-phoenix-browser is started by the shell and does nothing by itself.\n", stderr);
        return 2;
    }
    void* memory = ::mmap(nullptr, static_cast<std::size_t>(info.st_size), PROT_READ | PROT_WRITE, MAP_SHARED, memory_fd, 0);
    const auto* head = static_cast<const ipc::header*>(memory);
    if(memory == MAP_FAILED || head->magic != ipc::magic
        || static_cast<std::size_t>(info.st_size) < ipc::total_bytes(head->width, head->height))
    {
        std::fputs("xmb-phoenix-browser: that is not the shell's memory\n", stderr);
        return 2;
    }
    /* Not for the pages' processes. */
    ::fcntl(socket_fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(memory_fd, F_SETFD, FD_CLOEXEC);

    CefSettings settings;
    settings.windowless_rendering_enabled = true;
    settings.persist_session_cookies = true;
    settings.log_severity = LOGSEVERITY_ERROR;
    CefString(&settings.resources_dir_path) = "/usr/lib/cef";
    CefString(&settings.locales_dir_path) = "/usr/lib/cef/locales";
    if(const char* data = std::getenv("PHOENIX_BROWSER_DATA")) {
        CefString(&settings.root_cache_path) = data;
        CefString(&settings.cache_path) = std::string(data) + "/profile";
    }
    if(!CefInitialize(args, settings, application, nullptr)) {
        return CefGetExitCode();
    }
    {
        CefRefPtr<host> h(new host(memory));
        std::thread(take_orders).detach();
        CefRunMessageLoop();
        self = nullptr;
    }
    CefShutdown();
    return 0;
}

# The Internet Browser

A web page over the whole screen with the console's own bar, menu, pointer and
window list over it. The page is Chromium (CEF, off-screen) in a process of its
own, `xmb-phoenix-browser` (`src/browser/`), so a page that crashes does not take the
shell along and nothing runs while nobody browses. The shell's side is
`src/app/components/browser_view.*`.

Built with `ENABLE_BROWSER=ON`. Without it, Internet Browser opens the desktop's
default browser.

| Button | Does |
| --- | --- |
| left stick | pointer |
| right stick | scroll |
| directions | to the next link |
| ✕ | click; in a text field, the on-screen keyboard |
| ○ | leave a popup, full screen or zoom; else asks whether to close the browser. Held: closes the window |
| △ | menu |
| □ held | with the directions: scroll |
| L1 R1 | back, forward |
| L2 R2 | other windows; when zoomed, zoom out and in |
| L3 | window list |
| R3 | zoom |
| START | address |
| SELECT | bookmarks |

A real keyboard and mouse work as well (Ctrl+L, Ctrl+T, Ctrl+W, Ctrl+Tab, F5,
Alt+arrows).

**Kept in** `~/.local/share/xmb-phoenix/browser`, readable only by its owner: sign-ins,
bookmarks, history, home page. Downloads go to the desktop's download folder.

**Not there:** uploading a file from a page. The browser keeps running if the
overlay is closed over a game.

**Inferred:** where the menu sits on the screen.

Test: `tests/browser-test.py`.

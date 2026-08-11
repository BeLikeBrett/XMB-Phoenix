# Vendored Wayland protocols

`wlr-layer-shell-unstable-v1.xml` — from
[wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols),
`unstable/wlr-layer-shell-unstable-v1.xml`, version 5 of the protocol, MIT
licensed (see the copyright block at the top of the file).

It is vendored rather than found on the system because there is no
`wlr-protocols` package on every distribution, and `wayland-protocols` — which
*is* a dependency, for `xdg-shell` — does not ship it.

**One local edit:** the `get_layer_surface` request's last argument is renamed
`namespace` → `namespace_`. `wayland-scanner` emits argument names verbatim into
the generated C header, and `namespace` is a keyword in C++, so the unmodified
file does not compile in a C++ translation unit. Argument names never go on the
wire, so this changes nothing about the protocol. Other projects that consume
this protocol from C++ (Quickshell, for one) carry the same rename.

Redo the rename after any update from upstream.

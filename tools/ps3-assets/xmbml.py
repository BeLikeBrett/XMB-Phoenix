#!/usr/bin/env python3
"""Walk the PS3 XMB's own menu tree and resolve every row to its icon and label.

Sources, all tier 1-2 (firmware itself):
  dev_flash/vsh/resource/explore/xmb/category_*.xml   the menu tree (XMBML)
  dev_flash/vsh/resource/*.rco                        icon + string resources

The XMBML dialect:
  <View id="X"> <Items>    ordering: <Item> is a leaf, <Query> pulls in a View
                <Attributes> <Table key="K"> <Pair key=..><String>..
  A Query's src is  "#view"  (same file),
                    "xmb://localhost/%flash/xmb/<file>#<view>",
                    "sel://localhost/<predicate>?<file>#<view>"  (conditional).
"""
import os
import re
import sys
import glob
import json
import collections

FW = os.path.expanduser("~/.config/rpcs3/dev_flash")
XMBDIR = f"{FW}/vsh/resource/explore/xmb"
TEXTDIR = os.path.expanduser("~/rpcs3-xmb/rco-work/text")
DUMPDIR = os.path.expanduser("~/rpcs3-xmb/rco-work/dump")


# ---------------------------------------------------------------- strings

def load_strings(lang="English"):
    """msg id -> {rco: text}. Every RCO that defines the id is kept, because
    the same id can differ between plugins."""
    out = collections.defaultdict(dict)
    for path in glob.glob(f"{TEXTDIR}/*/{lang}/*.txt"):
        rco = path.split("/")[-3]
        key = os.path.basename(path)[:-4]
        raw = open(path, "rb").read()
        if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
            text = raw.decode("utf-16")
        else:
            text = raw.decode("utf-8", "replace")
        out[key][rco] = text.strip().replace("\n", "\\n")
    return out


# ---------------------------------------------------------------- images

GIM_MAGIC = b".GIM1.00\x00PSP\x00\x00\x00\x00"
GIM_FORMATS = {0: "RGBA5650", 1: "RGBA5551", 2: "RGBA4444", 3: "RGBA8888",
               4: "INDEX4", 5: "INDEX8", 6: "INDEX16", 7: "INDEX32",
               8: "DXT1", 9: "DXT3", 10: "DXT5"}


def gim_info(path, _cache={}):
    """(w, h, format) of a GIM texture's first IMAGE chunk, or None.

    Chunks are 16-byte-headed: >HHIII = type, pad, size, next, data_offset.
    Type 0x04 is IMAGE; its body starts with >HHHHHH = hdrsize, pad, format,
    swizzled, width, height.  Same layout tools/ps3-assets/gim2png.py uses.
    """
    if path in _cache:
        return _cache[path]
    import struct
    data = open(path, "rb").read()
    res = None
    if data[:16] == GIM_MAGIC:
        stack = [(0x10, len(data), 0)]
        while stack and res is None:
            off, end, depth = stack.pop()
            while off < end - 15:
                ctype, _, size, nxt, doff = struct.unpack(">HHIII",
                                                          data[off:off + 16])
                if size == 0 or off + size > len(data) + 16:
                    break
                if ctype == 0x04:                    # IMAGE
                    body = data[off + doff:off + doff + 12]
                    _, _, fmt, _, w, h = struct.unpack(">HHHHHH", body)
                    res = (w, h, GIM_FORMATS.get(fmt, f"fmt{fmt}"))
                    break
                if ctype in (0x02, 0x03) and depth < 4:   # FILE / PICTURE
                    stack.append((off + doff, off + size, depth + 1))
                if nxt == 0 or nxt < 16:
                    break
                off += nxt
    _cache[path] = res
    return res


def gim_size(path):
    info = gim_info(path)
    return info[:2] if info else None


def load_images():
    """image name -> [(rco, path, (w,h))]"""
    out = collections.defaultdict(list)
    for path in glob.glob(f"{DUMPDIR}/*/*.gim"):
        rco = os.path.basename(os.path.dirname(path))[len("vsh__resource__"):]
        name = os.path.basename(path)[:-4]
        out[name].append((rco, path, gim_size(path)))
    return out


# ---------------------------------------------------------------- xmbml

class Doc:
    def __init__(self, path):
        self.path = path
        self.name = os.path.basename(path)
        src = open(path, encoding="utf-8", errors="replace").read()
        self.views = {}
        for m in re.finditer(r'<View\s+id="([^"]+)"\s*>(.*?)</View>', src, re.S):
            self.views[m.group(1)] = m.group(2)

    def tables(self, view):
        """key -> {pair: value} for one View's <Attributes>."""
        body = self.views.get(view, "")
        attrs = re.search(r"<Attributes>(.*?)</Attributes>", body, re.S)
        out = {}
        if not attrs:
            return out
        for m in re.finditer(r'<Table\s+key="([^"]+)"\s*>(.*?)</Table>',
                             attrs.group(1), re.S):
            pairs = {}
            for p in re.finditer(
                    r'<Pair\s+key="([^"]+)"\s*>\s*<String>(.*?)</String>',
                    m.group(2), re.S):
                pairs[p.group(1)] = p.group(2).strip()
            out[m.group(1)] = pairs
        return out

    def items(self, view):
        """Ordered [(kind, key, attr, src)] for one View's <Items>."""
        body = self.views.get(view, "")
        block = re.search(r"<Items>(.*?)</Items>", body, re.S)
        if not block:
            return []
        out = []
        for m in re.finditer(r"<(Item|Query)\b(.*?)/>", block.group(1), re.S):
            kind, raw = m.group(1), m.group(2)
            get = lambda k: (re.search(rf'{k}="([^"]*)"', raw) or [None, None])[1]
            out.append((kind, get("key"), get("attr"), get("src")))
        return out


DOCS = {}


def doc(name):
    if name not in DOCS:
        DOCS[name] = Doc(f"{XMBDIR}/{name}")
    return DOCS[name]


def resolve(src, cur):
    """A Query src -> (docname, viewid, predicate or None)."""
    pred = None
    if src.startswith("sel://"):
        m = re.match(r"sel://localhost/([^?]*)\?(.*)", src)
        pred, src = m.group(1), m.group(2)
    src = re.sub(r"^xmb://localhost/%flash/xmb/", "", src)
    if "#" in src:
        f, v = src.split("#", 1)
    else:
        f, v = src, ""
    return (f or cur), v, pred


def walk(docname, view, depth, path, out, seen):
    key = (docname, view)
    if key in seen or depth > 8:
        return
    seen = seen | {key}
    d = doc(docname)
    tables = d.tables(view)
    for kind, k, attr, src in d.items(view):
        props = tables.get(attr or k, {})
        if kind == "Item":
            out.append(dict(depth=depth, path=path + [k], file=docname,
                            view=view, key=k, kind="item", **props))
        else:
            f, v, pred = resolve(src or "", docname)
            # A Query can itself carry a Table (a folder row with an icon).
            if props:
                out.append(dict(depth=depth, path=path + [k], file=docname,
                                view=view, key=k, kind="folder",
                                predicate=pred, **props))
                nd = depth + 1
            else:
                nd = depth        # pure segment split: not a visible row
            if v:
                try:
                    walk(f, v, nd, path + [k], out, seen)
                except FileNotFoundError:
                    out.append(dict(depth=nd, path=path + [k], file=f,
                                    view=v, key=k, kind="missing"))


def main():
    strings = load_strings()
    images = load_images()

    def s(msg, prefer):
        if not msg:
            return ""
        cand = strings.get(msg, {})
        if not cand:
            return "<no string>"
        for r in (prefer, "explore_category_sysconf", "sysconf_plugin",
                  "explore_plugin_full", "system_plugin"):
            if r in cand:
                return cand[r]
        return sorted(cand.items())[0][1]

    roots = sorted(os.path.basename(p) for p in glob.glob(f"{XMBDIR}/category_*.xml"))
    rows = []
    for r in roots:
        d = doc(r)
        if "root" not in d.views:
            continue
        out = []
        walk(r, "root", 0, [], out, frozenset())
        for e in out:
            e["column"] = r
        rows += out

    for e in rows:
        rco = e["column"].replace("category_", "explore_category_").replace(".xml", "")
        e["title"] = s(e.get("title_rsc"), rco)
        e["info"] = s(e.get("info_rsc"), rco)
        ic = e.get("icon_rsc")
        e["icon_sizes"] = sorted({f"{w}x{h}" for _, _, sz in images.get(ic, [])
                                  if sz for w, h in [sz]}) if ic else []
        e["icon_rcos"] = sorted({r for r, _, _ in images.get(ic, [])}) if ic else []

    json.dump(rows, open(os.path.expanduser("~/rpcs3-xmb/rco-work/xmb-menu-tree.json"), "w"),
              indent=1)

    if "--table" in sys.argv:
        for e in rows:
            ind = "  " * e["depth"]
            print(f"{e['column'][9:-4]:12s} {ind}{e['key']:34s} "
                  f"{e.get('icon_rsc',''):28s} {e['title'][:44]:44s} "
                  f"{','.join(e['icon_sizes'])}")
    print(f"\n{len(rows)} rows across {len(roots)} category files",
          file=sys.stderr)


if __name__ == "__main__":
    main()

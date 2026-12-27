#!/usr/bin/env python3
"""Maps decoded PS3 firmware resources onto XMB Phoenix's asset filenames.

Input is the output of gim2png.py (icons) and vag2wav.py (sounds) plus the
firmware font directory. Output is an `assets/ps3` tree that the build overlays
on top of the placeholder assets.

Anything the firmware has no sensible equivalent for is simply left alone, so
the placeholder underneath still shows rather than a missing texture.
"""
import shutil
import sys
from pathlib import Path

from PIL import Image, ImageDraw

# XMB Phoenix icon name -> firmware texture name.
ICONS = {
    # Crossbar columns. These are the in-game XMB's own category icons.
    "icon_category_users": "tex_user",
    "icon_game_default": "game_tex_default_ps3",
    "icon_game_disc": "item_tex_disc_bd",
    "icon_psn_store": "item_tex_ps_store",
    "icon_category_settings": "tex_sysconf",
    "icon_category_photo": "tex_photo",
    "icon_category_music": "tex_music",
    "icon_category_video": "tex_video",
    "icon_category_tv": "tex_tv",
    "icon_category_game": "tex_game",
    "icon_category_application": "item_tex_ps3util",
    "icon_category_network": "tex_network",
    "icon_category_friends": "tex_friend",

    # Power / session actions, which were all showing the toolbox placeholder.
    "icon_action_poweroff": "tex_power_off",
    "icon_action_quit": "tex_quit",
    "icon_action_reboot": "tex_update",
    "icon_action_suspend": "tex_power",
    "icon_action_lock": "tex_security",
    "icon_action_logout": "tex_user",

    # Settings entries.
    "icon_settings_personalization": "tex_thema",
    "icon_settings_video": "tex_display",
    "icon_settings_input": "tex_controller",
    "icon_settings_debug": "tex_console",
    "icon_settings_update": "tex_update",
    "icon_settings_reset": "tex_sett",
    "icon_settings_system": "tex_sett",
    "icon_settings_language": "tex_sett",
    "icon_settings_date-time-format": "tex_datetime",
    "icon_settings_background-type": "tex_thema",
    "icon_settings_vsync": "tex_display",
    "icon_settings_sample-count": "tex_display",
    "icon_settings_max-fps": "tex_display",
    "icon_settings_icon-glass-refraction": "tex_thema",
    "icon_settings_controller-type": "tex_controller",
    "icon_settings_controller-rumble": "tex_controller",
    "icon_settings_controller-analog-stick": "tex_controller",
    "icon_settings_controller-cursor-speed": "tex_controller",
    "icon_settings_show-fps": "tex_console",
    "icon_settings_show-mem": "tex_console",
    "icon_settings_autostart": "tex_sett",
    "icon_settings_toggle-background-blur": "tex_thema",
    "icon_settings-toggle-ingame-mode": "tex_game",
    "icon_settings_hide-power-options": "tex_power",
    "icon_settings_hide-login1-options": "tex_user",

    # Files and misc.
    # tex_file_icon is a 3 px strip, not a picture; the question mark is what the
    # console shows for something it cannot read.
    "icon_files_file": "tex_unknown_icon",
    "icon_files_folder": "item_tex_plain_folder",
    "icon_files_photo": "photo_tex_default",
    "icon_files_photo_folder": "photo_tex_album_default",
    "icon_files_photo_folder_pic": "photo_tex_album_pic",
    "icon_files_music": "music_tex_default",
    "icon_files_music_folder": "music_tex_album_default",
    "icon_files_music_folder_pic": "music_tex_album_pic",
    "icon_files_video": "video_tex_default",
    "icon_files_video_folder": "video_tex_album_default",
    "icon_cursor": "tex_pointer_arrow",
    "icon_bug": "tex_console",
    "icon_licenses": "tex_security",
    "icon_license": "tex_security",
}

# Button prompt glyphs. The firmware ships cross, circle and triangle, but no
# clean square, so make_square_glyph() draws one to match their stroke weight —
# otherwise two different prompts end up sharing the triangle.
BUTTON_GLYPHS = {
    "ok": "tex_cross",         # X confirms on this XMB's layout
    "cancel": "tex_circle",
    "options": "tex_triangle",
    "extra": "tex_square_synth",
    "left": "tex_arrow_left",
    "right": "tex_arrow_right",
    "up": "tex_arrow_up",
    "down": "tex_arrow_down",
}
# The browser's own art, kept apart because its names are as plain as "back".
BROWSER_ICONS = {
    **{k: f"tex_{k}" for k in ("view", "tool", "tab", "search", "file", "back", "forward",
                               "reload", "stop", "home", "bookmark", "history", "quit", "newtab",
                               "closetab", "closeothertabs", "ssl", "topbar")},
    "www": "tex_topbaricon",
    "pointer_hand": "tex_pointer_hand",
    "pointer_finger": "tex_pointer_finger",
    "pointer_pen": "tex_pointer_pen",
}
BUTTON_TYPES = ["default", "keyboard", "playstation", "xbox", "steam", "ouya"]

# XMB Phoenix sound name -> firmware sound name.
SOUNDS = {
    "cursor.wav": "snd_cursor",
    "ok.wav": "snd_decide",
    "cancel.wav": "snd_cancel",
    "option.wav": "snd_option",
    "category.wav": "snd_category_decide",
    "error.wav": "snd_error",
    "system_ok.wav": "snd_system_ok",
    "system_ng.wav": "snd_system_ng",
    "trophy.wav": "snd_trophy",
    # The shell's own expected names, kept pointing at the same waveforms.
    "NSE.ui.Confirm.wav": "snd_decide",
    "NSE.ui.Cancel.wav": "snd_cancel",
    "NSE.clicker.Cancel.wav": "snd_cancel",
    "NSE.questionMark.wav": "snd_option",
}

FONT = "SCE-PS3-RD-R-LATIN2.TTF"


def _supersampled(size, draw_fn, supersample=8):
    """Draws at N times the size and downsamples, for clean antialiased edges."""
    canvas = Image.new("RGBA", (size * supersample, size * supersample), (255, 255, 255, 0))
    draw_fn(ImageDraw.Draw(canvas), size * supersample, supersample)
    return canvas.resize((size, size), Image.LANCZOS)


def make_square_glyph(circle, dst):
    """The one face button the firmware's icon set has no clean copy of. Drawn to
    the circle's own canvas, ink box and stroke, so the four sit alike."""
    canvas = Image.open(circle).size[0]
    scale = canvas / 30

    def draw(d, full, ss):
        k = full / 30
        d.rounded_rectangle([6 * k, 6 * k, 24 * k, 24 * k], radius=1.6 * k,
                            outline=(255, 255, 255, 255), width=round(3 * k))
    _supersampled(round(30 * scale), draw).save(dst)


def make_button_glyphs(out_dir, size=256):
    """Redraws the PlayStation face buttons and arrows as clean vectors.

    The firmware's own glyphs are 30x30 (and the arrows 25x12), which is
    roughly native for a 720p console but visibly soft once the shell scales
    them up on a 1440p display — they read as blurry PNGs with a visible edge.
    These are pure geometry, so redrawing them loses no authenticity and gains
    a glyph that stays sharp at any size. Proportions and the 4/30 stroke
    weight are taken from the firmware art.
    """
    stroke = lambda full: max(1, round(full * 4 / 30))
    inset = lambda full: full * 2 / 30
    glyphs = {}

    def circle(d, full, ss):
        w = stroke(full)
        m = inset(full) + w / 2
        d.ellipse([m, m, full - m, full - m], outline=(255, 255, 255, 255), width=w)
    glyphs["cross"] = circle  # placeholder, replaced below

    def cross(d, full, ss):
        w = stroke(full)
        m = inset(full) + w
        d.line([m, m, full - m, full - m], fill=(255, 255, 255, 255), width=w)
        d.line([m, full - m, full - m, m], fill=(255, 255, 255, 255), width=w)

    def triangle(d, full, ss):
        w = stroke(full)
        m = inset(full) + w
        d.polygon([(full / 2, m), (full - m, full - m), (m, full - m)],
                  outline=(255, 255, 255, 255), width=w)

    def square(d, full, ss):
        w = stroke(full)
        m = inset(full) + w / 2
        d.rounded_rectangle([m, m, full - m, full - m], radius=full * 3 / 30,
                            outline=(255, 255, 255, 255), width=w)

    def arrow(direction):
        def draw(d, full, ss):
            m = full * 0.16
            mid = full / 2
            if direction == "left":
                pts = [(m, mid), (full - m, m), (full - m, full - m)]
            elif direction == "right":
                pts = [(full - m, mid), (m, m), (m, full - m)]
            elif direction == "up":
                pts = [(mid, m), (full - m, full - m), (m, full - m)]
            else:
                pts = [(mid, full - m), (full - m, m), (m, m)]
            d.polygon(pts, fill=(255, 255, 255, 255))
        return draw

    shapes = {
        "cross": cross, "circle": circle, "triangle": triangle, "square": square,
        "left": arrow("left"), "right": arrow("right"),
        "up": arrow("up"), "down": arrow("down"),
    }
    out_dir.mkdir(parents=True, exist_ok=True)
    written = {}
    for name, fn in shapes.items():
        path = out_dir / f"glyph_{name}.png"
        _supersampled(size, fn).save(path)
        written[name] = path
    return written


def sharpen_icon(src, dst, target=256):
    """Upscales a firmware icon with a smooth filter.

    The category art is 128x128 DXT5. Its block artifacts sit right on the
    alpha edge, and nearest/bilinear magnification at draw time makes them
    read as a hard outline. Resampling once, offline, with Lanczos softens
    that edge instead of amplifying it.
    """
    image = Image.open(src).convert("RGBA")
    if image.width >= target:
        image.save(dst)
        return
    image.resize((target, target), Image.LANCZOS).save(dst)


def main():
    icons_src = Path(sys.argv[1])
    sounds_src = Path(sys.argv[2])
    font_src = Path(sys.argv[3])
    out = Path(sys.argv[4])

    (out / "icons").mkdir(parents=True, exist_ok=True)
    (out / "sounds").mkdir(parents=True, exist_ok=True)

    placed = missing = 0

    # Draw the square before the mapping below looks for it.
    circle = icons_src / "tex_circle.png"
    if circle.exists():
        make_square_glyph(circle, icons_src / "tex_square_synth.png")

    for target, source in ICONS.items():
        src = icons_src / f"{source}.png"
        if src.exists():
            shutil.copyfile(src, out / "icons" / f"{target}.png")
            placed += 1
        else:
            print(f"  no firmware texture for {target} ({source})")
            missing += 1

    (out / "icons" / "browser").mkdir(exist_ok=True)
    for target, source in BROWSER_ICONS.items():
        found = [p for p in (icons_src / "webbrowser" / f"{source}.png", icons_src / f"{source}.png") if p.exists()]
        if found:
            shutil.copyfile(found[0], out / "icons" / "browser" / f"{target}.png")
            placed += 1
        else:
            print(f"  no firmware texture for the browser's {target} ({source})")
            missing += 1

    for action, source in BUTTON_GLYPHS.items():
        src = icons_src / f"{source}.png"
        if not src.exists():
            print(f"  no glyph {source} for button {action}")
            missing += 1
            continue
        for kind in BUTTON_TYPES:
            shutil.copyfile(src, out / "icons" / f"icon_button_{kind}_{action}.png")
            placed += 1

    for target, source in SOUNDS.items():
        src = sounds_src / f"{source}.wav"
        if src.exists():
            shutil.copyfile(src, out / "sounds" / target)
            placed += 1
        else:
            print(f"  no firmware sound for {target} ({source})")
            missing += 1

    if (font_src / FONT).exists():
        shutil.copyfile(font_src / FONT, out / FONT)
        placed += 1
    else:
        print(f"  no font at {font_src / FONT}")
        missing += 1

    print(f"\n{placed} asset(s) written to {out}, {missing} without a source")


if __name__ == "__main__":
    main()

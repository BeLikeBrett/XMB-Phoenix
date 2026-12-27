#!/bin/sh
# Rebuilds assets/ps3 from PS3 firmware resources.
#
# The XMB's own icons, sounds and font are Sony's. They are not in this repo
# and must not be committed to it (see .gitignore) — this fork descends from a
# GPLv3 project and has a remote. The build treats assets/ps3 as optional and
# falls back to the bundled placeholders when it is missing, so this script is
# only needed if you want the real thing.
#
# What it does:
#   1. downloads the firmware resource containers and system fonts
#   2. builds RCOMage (the only tool that reads .rco) and dumps them
#   3. decodes GIM textures to PNG and VAG sounds to WAV with tools/ps3-assets
#   4. maps them onto XMB Phoenix's asset filenames
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
WORK_DIR=${PHOENIX_PS3_WORK_DIR:-"${TMPDIR:-/tmp}/xmb-phoenix-ps3-assets"}
OUT_DIR="$ROOT_DIR/assets/ps3"

# Firmware 4.11 resources. The XMB's look barely changed across firmwares, and
# this tree is a plain checkout rather than a PUP that would need unpacking.
FW_BASE=${PHOENIX_PS3_FW_BASE:-"https://raw.githubusercontent.com/skrptktty/ps3-firmware-beginners-luck/master/PS3_411/update_files/dev_flash"}

RCOS="system_plugin.rco xmb_ingame.rco xmb_plugin_normal.rco
      friendim_plugin.rco friendml_plugin.rco profile_plugin.rco
      explore_plugin_full.rco explore_category_game.rco explore_category_music.rco
      explore_category_photo.rco explore_category_video.rco explore_category_network.rco
      explore_category_friend.rco explore_category_sysconf.rco explore_category_user.rco
      impose_plugin.rco
      osk_plugin.rco oskpanel_plugin.rco oskfullkeypanel_plugin.rco"
# Two of the console's programs. Kept apart from the above, whose textures are
# all decoded into one folder by name: these have names in common with them.
PROGRAM_RCOS="photoviewer_plugin.rco videoplayer_plugin.rco webbrowser_plugin.rco"
# Rodin regular is the XMB's UI face.
FONTS="SCE-PS3-RD-R-LATIN2.TTF SCE-PS3-RD-B-LATIN2.TTF SCE-PS3-RD-L-LATIN2.TTF"
# The stock user avatars are loose PNGs rather than RCO resources. 000 is the
# grey default the console gives a new account, and it is what the Users column
# actually draws on a user row -- a square plate, not the crossbar's house.
#
# The console ships **27** of them, 000-026 at 162x162, and they are the icons a
# PS3 account can wear: nine rounded-square smileys, nine silhouettes and nine
# glossy spheres, each in its own colour. The whole set is kept, because a
# Friend's row draws that Friend's own picture and one grey default down the
# column is not what the Friends category looks like.
AVATARS="000 001 002 003 004 005 006 007 008 009 010 011 012 013
         014 015 016 017 018 019 020 021 022 023 024 025 026"

for tool in curl git make python3 ffmpeg; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing required tool: $tool" >&2; exit 1; }
done
python3 -c "import PIL" 2>/dev/null || { echo "Missing python3 Pillow (pacman -S python-pillow)" >&2; exit 1; }

mkdir -p "$WORK_DIR/rco" "$WORK_DIR/font" "$WORK_DIR/dump" "$WORK_DIR/programs/rco" "$WORK_DIR/programs/dump"

echo "==> Downloading firmware resources into $WORK_DIR"
for f in $RCOS; do
    [ -s "$WORK_DIR/rco/$f" ] && continue
    curl -sfL -o "$WORK_DIR/rco/$f" "$FW_BASE/vsh/resource/$f" \
        || echo "  skipped $f (not in this firmware)"
done
for f in $PROGRAM_RCOS; do
    [ -s "$WORK_DIR/programs/rco/$f" ] && continue
    curl -sfL -o "$WORK_DIR/programs/rco/$f" "$FW_BASE/vsh/resource/$f" \
        || echo "  skipped $f (not in this firmware)"
done
for f in $FONTS; do
    [ -s "$WORK_DIR/font/$f" ] && continue
    curl -sfL -o "$WORK_DIR/font/$f" "$FW_BASE/data/font/$f" \
        || echo "  skipped $f"
done
mkdir -p "$WORK_DIR/boot"
# The coldboot chime. AC-3, not VAG, and a loose file rather than an RCO
# resource. coldboot.raf beside it is *not* audio — it is the boot animation's
# 3D scene — so do not reach for that one.
if [ ! -s "$WORK_DIR/boot/coldboot_stereo.ac3" ]; then
    curl -sfL -o "$WORK_DIR/boot/coldboot_stereo.ac3" "$FW_BASE/vsh/resource/coldboot_stereo.ac3" \
        || echo "  skipped coldboot_stereo.ac3"
fi
mkdir -p "$WORK_DIR/avatar"
for f in $AVATARS; do
    [ -s "$WORK_DIR/avatar/$f.png" ] && continue
    curl -sfL -o "$WORK_DIR/avatar/$f.png" "$FW_BASE/vsh/resource/explore/user/$f.png" \
        || echo "  skipped avatar $f"
done

# RCOMage is the only thing that reads .rco. Its VAG decoder is not used — see
# tools/ps3-assets/vag2wav.py for why — but its dumper is fine.
if [ ! -x "$WORK_DIR/RCOMage/src/rcomage" ]; then
    echo "==> Building RCOMage"
    [ -d "$WORK_DIR/RCOMage" ] || git clone -q --depth 1 \
        https://github.com/kakaroto/RCOMage.git "$WORK_DIR/RCOMage"
    # Its VSMX decompiler uses the three-argument Windows swprintf, which does
    # not compile against glibc.
    sed -i 's/swprintf (tmp, L" %ls,", prev->str);/swprintf (tmp, MAX_TEXT_LEN, L" %ls,", prev->str);/' \
        "$WORK_DIR/RCOMage/src/vsmx.c"
    (cd "$WORK_DIR/RCOMage" && ./autogen.sh >/dev/null 2>&1 && make -j"$(nproc)" >/dev/null 2>&1)
fi
RCOMAGE="$WORK_DIR/RCOMage/src/rcomage"
INI_DIR="$WORK_DIR/RCOMage/data"

echo "==> Dumping resource containers"
for rco in "$WORK_DIR"/rco/*.rco; do
    name=$(basename "$rco" .rco)
    mkdir -p "$WORK_DIR/dump/$name"
    "$RCOMAGE" dump "$rco" - --ini-dir "$INI_DIR" \
        --resdir "$WORK_DIR/dump/$name" --text - >/dev/null 2>&1 || true
done
for rco in "$WORK_DIR"/programs/rco/*.rco; do
    [ -s "$rco" ] || continue
    name=$(basename "$rco" .rco)
    mkdir -p "$WORK_DIR/programs/dump/$name"
    "$RCOMAGE" dump "$rco" - --ini-dir "$INI_DIR" \
        --resdir "$WORK_DIR/programs/dump/$name" --text - >/dev/null 2>&1 || true
done

echo "==> Decoding textures and sounds"
python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" \
    "$WORK_DIR/dump" "$WORK_DIR/icons" | tail -n 1
[ -d "$WORK_DIR/programs/dump/webbrowser_plugin" ] && \
    python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" \
        "$WORK_DIR/programs/dump/webbrowser_plugin" "$WORK_DIR/icons/webbrowser" | tail -n 1
python3 "$ROOT_DIR/tools/ps3-assets/vag2wav.py" \
    "$WORK_DIR/dump/system_plugin" "$WORK_DIR/sounds" >/dev/null
# The keyboard's own two sounds live in osk_plugin, not system_plugin: accepting
# the whole entry and cancelling it. Everything else the OSK plays -- moving
# between keys, pressing one -- is the crossbar's shared sample
# (docs/research/PS3-XMB-REFERENCE.md 7.5).
if [ -d "$WORK_DIR/dump/osk_plugin" ]; then
    python3 "$ROOT_DIR/tools/ps3-assets/vag2wav.py" \
        "$WORK_DIR/dump/osk_plugin" "$WORK_DIR/sounds" >/dev/null || true
fi

echo "==> Building the asset set"
# Never thrown away: much of the set in use was improved by hand afterwards, is
# not in git, and does not come back from a fresh fetch.
if [ -d "$OUT_DIR" ]; then
    KEPT="$OUT_DIR.before-$(date +%Y%m%d-%H%M%S)"
    mv "$OUT_DIR" "$KEPT"
    echo "    the set that was here is kept in $KEPT"
fi
python3 "$ROOT_DIR/tools/ps3-assets/build-asset-set.py" \
    "$WORK_DIR/icons" "$WORK_DIR/sounds" "$WORK_DIR/font" "$OUT_DIR"

# PlayStation Network. build-asset-set.py has no mapping for it because the
# column was only confirmed to exist once the crossbar was observed end to end
# (docs/research/PS3-XMB-REFERENCE.md §7.3), and unlike every other category it has no
# icon_* theme slot, so xmb_ingame.rco's copy is the only art there is.
if [ -f "$WORK_DIR/icons/tex_psn.png" ]; then
    cp "$WORK_DIR/icons/tex_psn.png" "$OUT_DIR/icons/icon_category_psn.png"
    echo "    icon_category_psn.png <- tex_psn"
fi

# The user row's avatar. build-asset-set.py only maps RCO resources, and this
# one is a loose PNG.
if [ -f "$WORK_DIR/avatar/000.png" ]; then
    cp "$WORK_DIR/avatar/000.png" "$OUT_DIR/icons/icon_user_avatar.png"
    echo "    icon_user_avatar.png <- explore/user/000.png"
fi

# The rest of the account icons, kept under their own numbers so a row can name
# the one it wants (icons/user/013.png). A Friend wears one of these.
mkdir -p "$OUT_DIR/icons/user"
_avatar_count=0
for f in $AVATARS; do
    [ -f "$WORK_DIR/avatar/$f.png" ] || continue
    cp "$WORK_DIR/avatar/$f.png" "$OUT_DIR/icons/user/$f.png"
    _avatar_count=$((_avatar_count + 1))
done
echo "    icons/user/*.png <- explore/user ($_avatar_count account icon(s))"

# The account icons float in the middle of a 162x162 canvas and each family
# leaves a different margin, so drawn as they come they fill 59-69% of a row's
# icon quad instead of filling it. Stripped and re-squared here.
python3 "$ROOT_DIR/tools/ps3-assets/trim-square.py" \
    "$OUT_DIR/icons/user/"*.png "$OUT_DIR/icons/icon_user_avatar.png" >/dev/null 2>&1 || true

# The Friends category's *own* default avatar, for a Friend with no picture.
# Note it is 128x128 here, not the 178x178 copy explore_plugin_full carries --
# 128 is the firmware's menu-row icon size, and a Friend's row is a menu row.
if [ -f "$WORK_DIR/dump/vsh__resource__explore_category_friend/tex_Avatar_Default.gim" ]; then
    python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" \
        "$WORK_DIR/dump/vsh__resource__explore_category_friend" \
        "$WORK_DIR/icons" tex_Avatar_Default >/dev/null
    cp "$WORK_DIR/icons/tex_Avatar_Default.png" "$OUT_DIR/icons/icon_friend_avatar.png"
    python3 "$ROOT_DIR/tools/ps3-assets/trim-square.py" \
        "$OUT_DIR/icons/icon_friend_avatar.png" >/dev/null 2>&1 || true
    echo "    icon_friend_avatar.png <- tex_Avatar_Default (explore_category_friend, 128x128)"
fi

# The Friend row's card pieces and its status badges (docs/FRIENDS.md §1.4b).
#
# Decoded straight from the friend dump rather than picked out of the flat icon
# set, for the same reason tex_Avatar_Default above is: that set is shared by
# every container and the last decode of a given name wins.
#
# The three card pieces are 54x57 white *masks* -- frames with the avatar window
# cut through them, plus a solid right cap. **Nothing draws them.** Sony's own
# Friends-list screenshot shows no slab behind the Online ID, so `_R` has no job
# at all, and `_LROUND`'s border is 9-12 px around a 38x39 window, which is a
# quarter of the window's width and cannot be the thin outline the screenshot
# shows the avatar wearing. They are extracted anyway, all three, because
# `_LROUND` is confirmed real and someone will work out what draws it.
#
# tex_indi_Message, _None and _NewRoom are carried and unused -- no row can say
# it has a message or a new chat room yet. tex_indi_Me is deliberately *not*
# carried: at 300x44 it is a wide strip rather than a badge, so your own entry
# is a differently-shaped element, and nothing is sourced about its layout.
#
# item_tex_CardBallon (120x66) is the **comment balloon** the console draws above
# the Online ID of the *focused* row -- the name is Sony's own, "the balloon on
# the card". It is pure white and fully opaque with a rounded body, a tail at the
# bottom left and a soft drop shadow, which is exactly what the hardware
# photographs show.
#
# tex_speech_balloon (450x87) was tried first and is **not** it: a flat light
# grey at 0.77 alpha with no shadow, which over a coloured card comes out
# grey-tinted where the console's is white. It is carried anyway, unused, because
# it is plainly a balloon of some kind and something else may draw it.
#
# RCOMage names its dump directory after the RCO's own path, so this looks for
# both the prefixed and bare forms: firmware files dump as
# vsh__resource__explore_category_friend, which is the name the avatar block
# above already uses.
_friend_dump="$WORK_DIR/dump/vsh__resource__explore_category_friend"
[ -d "$_friend_dump" ] || _friend_dump="$WORK_DIR/dump/explore_category_friend"
if [ -d "$_friend_dump" ]; then
    python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" "$_friend_dump" "$WORK_DIR/icons/friend" \
        item_tex_FriendCardLROUND item_tex_FriendCardLSQUARE item_tex_FriendCardR \
        tex_indi_Sign_in tex_indi_Sign_out tex_indi_AFK tex_indi_Game \
        tex_indi_Message tex_indi_None tex_indi_NewRoom \
        item_tex_CardBallon tex_speech_balloon >/dev/null
    mkdir -p "$OUT_DIR/icons/friend"
    _friend_count=0
    for pair in "card_left_round:item_tex_FriendCardLROUND" \
                "card_left_square:item_tex_FriendCardLSQUARE" \
                "card_right:item_tex_FriendCardR" \
                "comment_balloon:item_tex_CardBallon" \
                "speech_balloon:tex_speech_balloon" \
                "indi_online:tex_indi_Sign_in" \
                "indi_offline:tex_indi_Sign_out" \
                "indi_not_available:tex_indi_AFK" \
                "indi_in_game:tex_indi_Game" \
                "indi_message:tex_indi_Message" \
                "indi_new_room:tex_indi_NewRoom" \
                "indi_none:tex_indi_None"; do
        name=${pair%%:*}; tex=${pair##*:}
        [ -f "$WORK_DIR/icons/friend/$tex.png" ] || continue
        cp "$WORK_DIR/icons/friend/$tex.png" "$OUT_DIR/icons/friend/$name.png"
        _friend_count=$((_friend_count + 1))
    done
    echo "    icons/friend/*.png <- explore_category_friend" \
         "($_friend_count card piece(s) and badge(s))"

    # **Do Not Disturb — ours, generated, not extracted.** The console has no
    # such state and so ships no `tex_indi_*` for it (docs/FRIENDS.md §1.4c), but
    # the Friends column is backed by Discord, which does. The badge is drawn
    # onto the console's own 26 px disc so it matches the set it sits in exactly;
    # the recipe is the script, which is why nothing has to be committed into the
    # gitignored assets/ps3/ tree. Run here so a re-fetch reproduces it instead
    # of quietly dropping it.
    python3 "$ROOT_DIR/tools/ps3-assets/make-dnd-badge.py" || \
        echo "    (Do Not Disturb badge not generated -- needs Pillow)"

    # The Message Box's own icons — the category card, the Received/Sent trays,
    # Create Message, and the per-message read/unread/sent/pin/clip states — all
    # live in explore_category_friend too, and are the real thing rather than the
    # hand-drawn stand-ins (2026-08-16).
    python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" "$_friend_dump" "$WORK_DIR/icons/friend" \
        item_tex_Messages item_tex_InBox item_tex_OutBox item_tex_NewMessage \
        tex_Message_Read tex_Message_Unread tex_Message_Sent \
        tex_Message_Parts_Pin tex_Message_Parts_Clip >/dev/null
    _msg_count=0
    for pair in "../icon_category_messages:item_tex_Messages" \
                "../icon_message_received:item_tex_InBox" \
                "../icon_message_sent:item_tex_OutBox" \
                "../icon_message_create:item_tex_NewMessage" \
                "../icon_message_read:tex_Message_Read" \
                "../icon_message_unread:tex_Message_Unread" \
                "../icon_message_sent_indi:tex_Message_Sent" \
                "../icon_message_pin:tex_Message_Parts_Pin" \
                "../icon_message_clip:tex_Message_Parts_Clip"; do
        name=${pair%%:*}; tex=${pair##*:}
        [ -f "$WORK_DIR/icons/friend/$tex.png" ] || continue
        cp "$WORK_DIR/icons/friend/$tex.png" "$OUT_DIR/icons/friend/$name.png"
        _msg_count=$((_msg_count + 1))
    done
    echo "    icons/icon_message_*.png <- explore_category_friend" \
         "($_msg_count message icon(s))"
fi

# The photo viewer's own art, and then the four Messages icons drawn again sharp
# over the firmware's small ones.
python3 "$ROOT_DIR/tools/ps3-assets/plugin-icons.py" "$WORK_DIR/programs/dump" "$OUT_DIR/icons"
[ -f "$OUT_DIR/icons/icon_message_received.png" ] && \
    python3 "$ROOT_DIR/tools/ps3-assets/draw-message-icons.py" || true

# The coldboot chime, decoded whole. **Do not trim the silence.** The file is a
# 10.016 s slot with the chime audible from 0.50 s to 8.61 s; the 0.5 s of lead
# in is deliberate, because the audio and the boot animation share one timeline
# and start together. Stripping it desynchronises the chime from the logo.
if [ -s "$WORK_DIR/boot/coldboot_stereo.ac3" ]; then
    mkdir -p "$OUT_DIR/sounds"
    ffmpeg -y -loglevel error -i "$WORK_DIR/boot/coldboot_stereo.ac3" \
        -c:a pcm_s16le "$OUT_DIR/sounds/coldboot.wav"
    echo "    sounds/coldboot.wav <- coldboot_stereo.ac3 (10.016 s, silence intact)"
fi

# The on-screen keyboard's own sounds and skin.
#
# The sounds are `snd_oskenter` / `snd_oskcancel`; the shell falls back to its
# generic confirm/cancel pair without them (docs/research/PS3-XMB-REFERENCE.md 7.5g).
mkdir -p "$OUT_DIR/sounds"
_osk_snd=0
for snd in snd_oskenter snd_oskcancel; do
    if [ -f "$WORK_DIR/sounds/$snd.wav" ]; then
        cp "$WORK_DIR/sounds/$snd.wav" "$OUT_DIR/sounds/$snd.wav"
        _osk_snd=$((_osk_snd + 1))
    fi
done
[ "$_osk_snd" -gt 0 ] && echo "    sounds/snd_osk*.wav <- osk_plugin ($_osk_snd sound(s))"

# The key art. Which texture is which key is settled in 7.5f -- note the grid
# uses BUTTON_BASE_WHITE and the character-set keys BUTTON_BASE_E, both from
# *oskfullkeypanel*, which ships bases oskpanel does not. The label art
# (EN_LABEL_*, LABEL_L1 and friends) is what 7.5 wrongly recorded as absent.
mkdir -p "$OUT_DIR/osk"
_osk_tex=0
for tex in BUTTON_BASE_WHITE BUTTON_BASE_E BUTTON_BASE_B BUTTON_BASE_B_S \
           BUTTON_BASE_G BUTTON_BASE_P BUTTON_BASE_SHORT BUTTON_BASE_O \
           BUTTON_FORCUS BASE_SYMBOL \
           EN_LABEL_SPACE EN_LABEL_DELETE EN_LABEL_RETURN EN_LABEL_MODE EN_LABEL_CLOSE \
           LABEL_TRIANGLE LABEL_SQUARE LABEL_L1 LABEL_R1 LABEL_SELECT LABEL_START \
           LR2_HELP MODE_SYMBOL MODE_SYMBOL_PICT MODE_FULLKEY MODE_MENU \
           KEYTOP_COPY KEYTOP_PASTE aA aaAaAA \
           tbase0x0 tbase0x1 tbase0x2 \
           tbase1x0 tbase1x1 tbase1x2 tbase1x0_3L tbase1x1_3L tbase1x2_3L \
           tbase2x0 tbase2x1 tbase2x2 tbase2x3 \
           tbase3x0 tbase3x1 tbase3x2 tbase4x0 tbase4x1 tbase4x2 \
           separate_input_window_base osk_icon \
           LABEL_L2 LABEL_R2 LABEL_UP LABEL_DOWN LABEL_LEFT LABEL_RIGHT \
           SCROLL_BASE SCROLL_KNOB \
           MODE_BASE MODE_GUIDE_ALPHABET MODE_GUIDE_ALPHABET_CAP MODE_GUIDE_NM_H \
           MODE_GUIDE_ALPHABET_ACCENT MODE_GUIDE_ALPHABET_ACCENT_CAP \
           MODE_GUIDE_URL MODE_10KEY MODE_OPTION FUNCTION_JP_ABC \
           CANDIDATE_WINDOW0x0 CANDIDATE_WINDOW0x1 CANDIDATE_WINDOW0x2 \
           CANDIDATE_WINDOW1x0 CANDIDATE_WINDOW1x1 CANDIDATE_WINDOW1x2 \
           CANDIDATE_WINDOW2x0 CANDIDATE_WINDOW2x1 CANDIDATE_WINDOW2x2; do
    for src in "$WORK_DIR/icons/$tex.png" "$WORK_DIR/icons/osk/$tex.png"; do
        [ -f "$src" ] || continue
        cp "$src" "$OUT_DIR/osk/$tex.png"
        _osk_tex=$((_osk_tex + 1))
        break
    done
done
[ "$_osk_tex" -gt 0 ] && echo "    osk/*.png <- osk plugins ($_osk_tex texture(s))"

# The message screens' own art, from `friendim_plugin` (the message view) and
# `friendml_plugin` (the list). Same arrangement as the OSK skin: the component
# looks each one up by its firmware name and draws the element itself if it is
# missing, so a tree without these degrades rather than breaks.
mkdir -p "$OUT_DIR/msg"
_msg_tex=0
for tex in tex_message_field tex_back_paper tex_line \
           tex_bottom_button tex_bottom_button_focus \
           tex_button tex_button_focus tex_button_shadow \
           friend_icon friend_icon_shadow friend_avatar_bg Base_Clip Attach_Clip \
           tex_arrow_up_large tex_arrow_down_large \
           tex_Message_Unread tex_Message_Read tex_Message_Sent tex_aa_plane; do
    for src in "$WORK_DIR/icons/$tex.png" "$WORK_DIR/icons/msg/$tex.png"; do
        [ -f "$src" ] || continue
        cp "$src" "$OUT_DIR/msg/$tex.png"
        _msg_tex=$((_msg_tex + 1))
        break
    done
done
[ "$_msg_tex" -gt 0 ] && echo "    msg/*.png <- friendim/friendml plugins ($_msg_tex texture(s))"

# The **notification toasts**, from `system_plugin` (§7.2). `tex_notification` is
# the plate itself -- a 64x64 rounded grey slab, nine-sliced -- and the rest are
# the 100x100 icons that ride on it, one per kind of event. Named after the
# firmware the same way the OSK skin is, so the component looks each one up and
# falls back to drawing the plate itself when a tree has none of this.
mkdir -p "$OUT_DIR/notif"
_notif_tex=0
for tex in tex_notification tex_notification_info tex_notification_caution \
           tex_notification_friend tex_notification_music tex_notification_settings \
           tex_notification_headset tex_notification_keypad tex_notification_mediasever \
           tex_notification_psbutton_insensitive \
           tex_notification_trophy_bronze tex_notification_trophy_silver \
           tex_notification_trophy_gold tex_notification_trophy_platinum; do
    src="$WORK_DIR/icons/$tex.png"
    [ -f "$src" ] || continue
    cp "$src" "$OUT_DIR/notif/$tex.png"
    _notif_tex=$((_notif_tex + 1))
done
[ "$_notif_tex" -gt 0 ] && echo "    notif/*.png <- system_plugin ($_notif_tex texture(s))"

# The **friend profile** screen's art, from `profile_plugin` — the screen you get
# pressing X on a Friend. The nine option buttons are the interesting part: they
# are 90x60 white-on-transparent icons that sit on the `tex_card_button` plate,
# and which of them appear depends on the Friend's state (Sony's own manual,
# docs/research/PS3-XMB-REFERENCE.md S7.7). Copied wholesale rather than by name because
# the plugin is small and every texture in it belongs to this one screen.
mkdir -p "$OUT_DIR/prof"
_prof_tex=0
for src in "$WORK_DIR/icons/prof/"*.png "$WORK_DIR/icons/profile_plugin/"*.png; do
    [ -f "$src" ] || continue
    cp "$src" "$OUT_DIR/prof/"
    _prof_tex=$((_prof_tex + 1))
done
[ "$_prof_tex" -gt 0 ] && echo "    prof/*.png <- profile_plugin ($_prof_tex texture(s))"

# Settings rows whose label matches a row in the console's own Settings column
# take the console's icon for that row, from the table in
# docs/research/PS3-XMB-REFERENCE.md §3.3. build-asset-set.py predates that table and
# guesses by theme instead, which put a bare controller on Accessory Settings
# where the console uses a wrench beside a peripheral.
#
#   Accessory Settings  tex_pd       System Settings  tex_console
#   Debug Settings      tex_update   (the console's own console_qa row reuses it)
# Two more the mapper misses, both needed once the Settings rows were compared
# against the console side by side (2026-08-15):
#
#   tex_sound  Sound Settings' own icon -- a wrench beside a speaker. Without
#              it the row falls back to the Music *category* art, a bare note
#              with no wrench, and it is the one Settings row that does not
#              carry the wrench every other row has.
#   tex_sett   the plain wrench alone. This is what the console puts on every
#              *leaf* setting row -- Theme, Colour, Background, Font, PS -
#              Upscaler. Composite wrench+object icons belong to the rows that
#              open a submenu, not to the settings inside one.
for pair in "icon_settings_input:tex_pd" \
            "icon_settings_system:tex_console" \
            "icon_settings_debug:tex_update" \
            "icon_settings_sound:tex_sound" \
            "icon_settings_network:tex_network" \
            "icon_settings_datetime:tex_datetime" \
            "icon_settings_generic:tex_sett"; do
    name=${pair%%:*}; tex=${pair##*:}
    if [ -f "$WORK_DIR/icons/$tex.png" ]; then
        cp "$WORK_DIR/icons/$tex.png" "$OUT_DIR/icons/$name.png"
        echo "    $name.png <- $tex (§3.3 label match)"
    fi
done

# Three more the mapper has no slot for (2026-08-15). The Network column's two
# rows and the clock bar's own glyph:
#
#   tex_browser  Internet Browser -- the dotted WWW globe
#   tex_kensaku  Internet Search  -- "kensaku", the magnifier
#
# Both live in explore_category_network rather than sysconf, which is why the
# settings loop above does not reach them.
for pair in "icon_network_browser:tex_browser" \
            "icon_network_search:tex_kensaku"; do
    name=${pair%%:*}; tex=${pair##*:}
    if [ -f "$WORK_DIR/icons/$tex.png" ]; then
        cp "$WORK_DIR/icons/$tex.png" "$OUT_DIR/icons/$name.png"
        echo "    $name.png <- $tex"
    fi
done

# The clock glyph beside the time. tex_bar_time_icon is a 46x46 atlas holding
# *two* clocks, a small one top left and the bar's own bottom right; only the
# larger is wanted, so it is cropped to its alpha bounds rather than copied
# whole. sysconf_plugin, so it needs decoding straight from the dump.
if [ -f "$WORK_DIR/dump/vsh__resource__sysconf_plugin/tex_bar_time_icon.gim" ]; then
    python3 "$ROOT_DIR/tools/ps3-assets/gim2png.py" \
        "$WORK_DIR/dump/vsh__resource__sysconf_plugin" "$WORK_DIR/icons" tex_bar_time_icon >/dev/null
    python3 - "$WORK_DIR/icons/tex_bar_time_icon.png" "$OUT_DIR/icons/icon_clock.png" <<'PYEOF'
import sys
import numpy as np
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGBA")
alpha = np.asarray(im)[..., 3]
ys, xs = np.where(alpha[14:42, 24:46] > 20)
im.crop((24 + xs.min(), 14 + ys.min(), 24 + xs.max() + 1, 14 + ys.max() + 1)).save(sys.argv[2])
PYEOF
    echo "    icon_clock.png <- tex_bar_time_icon (larger of the two glyphs)"
fi

# Sign Out has no console equivalent — the PS3's Users column offers "Create
# New User" and "Turn Off System" and nothing else — so this is a substitution,
# not a match: tex_go_custom is the firmware's "go there" arrow pointing into a
# screen, which is what signing out does. The default that ships otherwise is
# the Users *house*, which reads as the category rather than as an action.
if [ -f "$WORK_DIR/icons/tex_go_custom.png" ]; then
    cp "$WORK_DIR/icons/tex_go_custom.png" "$OUT_DIR/icons/icon_action_logout.png"
    echo "    icon_action_logout.png <- tex_go_custom (substitution)"
fi

# The extracted category icons are the RCO's flat DXT5 fallback art, not the
# theme's lit art (§1). Rebuild the shading the console's icons have; see the
# tool's docstring for the measurements and for what it does and does not claim.
python3 "$ROOT_DIR/tools/ps3-assets/shade-icons.py" "$OUT_DIR/icons"

echo
echo "Done. Re-run cmake to stage them:"
echo "    cmake --preset dev && cmake --build --preset dev"

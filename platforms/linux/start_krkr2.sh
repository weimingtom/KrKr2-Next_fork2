#!/bin/bash

. /etc/profile

romfile="$1"
if [ -z "$romfile" ]; then
    echo "Usage: $0 <game.xp3>"
    exit 2
fi

prodir="/storage/.config/krkr2"
package_dir="/usr/config/krkr2"

if [ ! -d "$prodir" ]; then
    if [ -d "$package_dir" ]; then
        mkdir -p "/storage/.config"
        cp -rf "$package_dir" "/storage/.config/"
    else
        mkdir -p "$prodir"
    fi
    chmod -R 777 "$prodir"
fi

if [ ! -f "$prodir/krkr2.gptk" ] && [ -f "$package_dir/krkr2.gptk" ]; then
    cp -f "$package_dir/krkr2.gptk" "$prodir/krkr2.gptk"
fi

# Prefer a CJK-capable default font next to the game data / package dir.
# Without this, configmode.ks aborts on [ch]/[graph] with "Can't open font file".
ensure_default_font() {
    local dest="$1/default.ttf"
    [ -f "$dest" ] && return 0
    local candidate
    for candidate in \
        /storage/.config/emulationstation/resources/DroidSansFallbackFull.ttf \
        /storage/.config/commander-baidupcs/res/DroidSansFallback.ttf \
        /storage/.config/scummvm/themes/themes/fonts-cjk/NotoSansSC-Regular.otf \
        /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf \
        /usr/share/fonts/liberation/LiberationSans-Regular.ttf
    do
        if [ -f "$candidate" ]; then
            cp -f "$candidate" "$dest" 2>/dev/null || true
            [ -f "$dest" ] && return 0
        fi
    done
    return 1
}
ensure_default_font "$prodir" || true
if [ -d "/storage/krkr2" ]; then
    ensure_default_font "/storage/krkr2" || true
fi

if [ -x "$prodir/krkr2" ]; then
    krkr2_bin="$prodir/krkr2"
elif [ -x "$package_dir/krkr2" ]; then
    krkr2_bin="$package_dir/krkr2"
elif [ -x "/storage/krkr2/krkr2_sdl2" ]; then
    # Development fallback used by manual ROCKNIX deployments.
    krkr2_bin="/storage/krkr2/krkr2_sdl2"
else
    echo "KrKr2 executable not found"
    exit 1
fi

if command -v set_kill >/dev/null 2>&1; then
    set_kill set "-9 $(basename "$krkr2_bin")"
fi

chmod 666 /dev/uinput 2>/dev/null || true
cd "$prodir" || exit 1
rm -f ./log.txt

gptokeyb -k "krkr2_sdl2" -c /storage/krkr2/krkr2.gptk &
gptokeyb_pid=$!
cleanup() {
    kill -9 "$gptokeyb_pid" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

"$krkr2_bin" "$romfile" 2>&1 | tee -a ./log.txt
exit_code=${PIPESTATUS[0]}
exit "$exit_code"

#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Takes the screenshots in docs/screenshots. Each one runs the app on a fixture in its own headless
# KWin Wayland session, and KWin saves the window with its title bar and shadow. The metainfo's use
# Plasma's default settings, as Flathub asks. The README's, in docs/screenshots/readme, use the
# Darkly application style and window decoration and the Breeze Chameleon icons.
#
#   tools/take-screenshots.sh <build-dir> [<output-dir>]
#
# Needs KWin 6.6 or later, Breeze, Darkly (github.com/Bali10050/Darkly) installed with its
# Darkly.colors in /usr/share/color-schemes, the "Breeze Chameleon Light" and "Breeze Chameleon
# Dark" folders of github.com/L4ki/Breeze-Chameleon-Icons in /usr/share/icons, Plasma's Qt
# integration, Noto fonts, plasma-wayland-protocols, wayland-scanner, dbus-run-session, a C
# compiler, g++ and Qt's D-Bus development files. optipng is used if installed.
#
# KWin draws with Mesa's software OpenGL, which needs read and write access to a DRM render node.
# Without a GPU, the vgem kernel module provides one. KWin only rounds a window's bottom corners
# when it composites with OpenGL.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")

# Where the window's contents start on the screen, and the screen's size.
left=100 top=100
width=1600 height=1200

# One screenshot, run by the main part below inside its own D-Bus session.
#   --shot <out.png> <breeze|darkly|darkly-dark> <expand-first-row: 0|1> <fixture> [app args...]
if [ "${1-}" = --shot ]; then
    out=$2 look=$3 expand=$4 fixture=$5
    shift 5
    config=$(mktemp -d)
    export XDG_RUNTIME_DIR=$config/run XDG_CONFIG_HOME=$config
    mkdir -m 700 "$XDG_RUNTIME_DIR"
    if [ "$look" != breeze ]; then
        {
            if [ "$look" = darkly-dark ]; then
                cat /usr/share/color-schemes/Darkly.colors
                printf '\n[General]\nColorScheme=Darkly\n'
                printf '\n[Icons]\nTheme=Breeze Chameleon Dark\n'
            else
                printf '\n[Icons]\nTheme=Breeze Chameleon Light\n'
            fi
            printf '\n[KDE]\nwidgetStyle=Darkly\n'
        } >"$config/kdeglobals"
        cat >"$config/kwinrc" <<'EOF'
[org.kde.kdecoration2]
library=org.kde.darkly
theme=Darkly
BorderSize=None
BorderSizeAuto=false
EOF
        # A lighter shadow than Darkly's default of 50.
        cat >"$config/darklyrc" <<'EOF'
[Common]
ShadowStrength=40
EOF
    fi
    # Installs the app's desktop file and icon for the session, as a package does, so KWin draws
    # the title bar's icon from the icon theme. Otherwise it draws the pixmap Qt sends, and Qt up
    # to 6.12.1 sends it with straight alpha where KWin reads premultiplied (QTBUG-152458), which
    # leaves coloured specks around its edges.
    id=io.github.Mahir007.EacReadyChecker
    mkdir -p "$config/share/applications" "$config/share/icons/hicolor/scalable/apps"
    cp "$repo/packaging/$id.desktop" "$config/share/applications/"
    cp "$repo/packaging/icons/$id.svg" "$config/share/icons/hicolor/scalable/apps/"
    export XDG_DATA_DIRS=$config/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}

    export XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 QT_QPA_PLATFORM=wayland
    export KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1
    unset DISPLAY QT_QPA_PLATFORMTHEME QT_STYLE_OVERRIDE
    export WAYLAND_DISPLAY=eacheck-screenshots

    pids=()
    trap 'kill "${pids[@]}" 2>/dev/null; rm -rf "$config"' EXIT
    # Qt sends the log to the journal instead when it can. The KWin script below reports through it.
    QT_FORCE_STDERR_LOGGING=1 kwin_wayland --virtual --no-lockscreen --width "$width" --height "$height" \
        --socket "$WAYLAND_DISPLAY" >"$config/kwin.log" 2>&1 &
    pids+=($!)
    for _ in $(seq 100); do
        busctl --user status org.kde.KWin.ScreenShot2 >/dev/null 2>&1 && break
        sleep 0.2
    done
    if ! grep -q 'OpenGL' <(busctl --user call org.kde.KWin /KWin org.kde.KWin supportInformation); then
        echo "KWin isn't compositing with OpenGL; check access to /dev/dri/renderD*" >&2
        exit 1
    fi

    "$app" --sysroot "$repo/tests/fixtures/$fixture" "$@" >/dev/null 2>&1 &
    pids+=($!)

    # Moves the window so its contents start at left,top, and activates it.
    cat >"$config/place.js" <<EOF
for (const w of workspace.windowList()) {
    if (w.caption !== "EACheck")
        continue;
    const f = w.frameGeometry, c = w.clientGeometry;
    w.frameGeometry = {x: $left - (c.x - f.x), y: $top - (c.y - f.y), width: f.width, height: f.height};
    workspace.activeWindow = w;
    console.log("eacheck-placed");
}
EOF
    for _ in $(seq 50); do
        id=$(busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting loadScript ss \
            "$config/place.js" place | cut -d' ' -f2)
        busctl --user call org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script run
        busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting unloadScript s place >/dev/null
        grep -q eacheck-placed "$config/kwin.log" && break
        sleep 0.2
    done
    if ! grep -q eacheck-placed "$config/kwin.log"; then
        echo "The window didn't open" >&2
        exit 1
    fi
    sleep 2 # the checks run and the icons fade in
    if [ "$expand" = 1 ]; then
        # The first row's centre is 92 px below the top of the window's contents.
        "$click" $((left + 250)) $((top + 92)) $((width - 1)) $((height - 1))
        sleep 1 # the hover fades out
    fi
    "$grab" "$out"
    exit
fi

if [ $# -lt 1 ]; then
    echo "usage: $0 <build-dir> [<output-dir>]" >&2
    exit 1
fi
app=$(cd "$1" && pwd)/bin/eac-ready-checker
export app
outdir=${2:-$repo/docs/screenshots}
mkdir -p "$outdir/readme"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export grab=$tmp/grab-window click=$tmp/click
# shellcheck disable=SC2046 # pkg-config prints several words
g++ -std=c++20 -fPIC -o "$grab" "$here/grab-window.cpp" $(pkg-config --cflags --libs Qt6Gui Qt6DBus)
protocol=/usr/share/plasma-wayland-protocols/fake-input.xml
wayland-scanner client-header "$protocol" "$tmp/fake-input-client.h"
wayland-scanner private-code "$protocol" "$tmp/fake-input.c"
# shellcheck disable=SC2046
cc -I"$tmp" -o "$click" "$here/click.c" "$tmp/fake-input.c" $(pkg-config --cflags --libs wayland-client)

shot() {
    echo "$1"
    dbus-run-session -- "$here/take-screenshots.sh" --shot "$outdir/$1" "${@:2}"
    if command -v optipng >/dev/null; then optipng -quiet -o5 -strip all "$outdir/$1"; fi
}
shot ready.png breeze 0 fedora-ready --elevate
shot needs-admin.png breeze 0 fedora-ready
shot not-ready.png breeze 1 fedora44-vmware-akmods --elevate
shot readme/needs-admin.png darkly 0 fedora-ready
shot readme/ready-dark.png darkly-dark 0 fedora-ready --elevate

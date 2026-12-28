#!/bin/sh
# Standalone install from a trusted staged tree containing system/, bin/,
# qml/, pages/, icons/ and optionally wad/. Reboot to activate.
set -eu
umask 022
cd "$(dirname "$0")/.."
base=/opt/nac-doom
etc=/etc/systemd/system
units='nac-doom-overlay.service nac-doomd.service'
[ "$(id -u)" = 0 ]
for path in "$base" "$etc/nac-doom-overlay.service" "$etc/nac-doomd.service"; do
    [ ! -e "$path" ] && [ ! -L "$path" ] || { echo "Already exists: $path" >&2; exit 1; }
done
for u in $units; do
    for link in "$etc"/*.wants/"$u"; do
        [ ! -L "$link" ] && [ ! -e "$link" ] || exit 1
    done
done
mkdir "$base"
copied=
enabled=
rollback() {
    trap - EXIT HUP INT TERM
    for u in $enabled; do systemctl disable "$u" || :; done
    for u in $copied; do rm -f "$etc/$u"; done
    rm -rf "$base"
    systemctl daemon-reload || :
}
trap rollback EXIT
trap 'exit 1' HUP INT TERM
mkdir "$base/bin" "$base/wad" "$base/qml" "$base/icons" "$base/pages" "$base/system"
binary=bin/nac-doom-armv7
[ -f "$binary" ] || binary=bin/nac-doom
[ -f "$binary" ] || binary=dist/bin/nac-doom-armv7
cp "$binary" "$base/bin/nac-doom"
chmod 755 "$base/bin/nac-doom"
for f in qml/DoomApp.qml icons/doom icons/doom_click icons/doom_disable pages/pages.txt \
    pages/INTERNET_0006SkinLogic.qml system/*.sh system/*.service; do
    [ -s "$f" ]
    cp "$f" "$base/$f"
    chmod 644 "$base/$f"
done
cp system/nac-doom.conf "$base/nac-doom.conf"
for f in wad/doom1.wad wad/freedoom1.wad; do
    if [ -f "$f" ]; then cp "$f" "$base/$f"; fi
done
sh "$base/system/overlay.sh" check
for u in $units; do
    copied="$copied $u"
    cp "$base/system/$u" "$etc/$u"
done
systemctl daemon-reload
for u in $units; do
    enabled="$enabled $u"
    systemctl enable "$u"
done
touch "$base/.standalone"
trap - EXIT HUP INT TERM
echo 'Installed. Configure the parking hook and IWAD before reboot.'

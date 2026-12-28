#!/bin/sh
# Removes the standalone installation including its local config and IWAD copies.
set -eu
base=/opt/nac-doom
etc=/etc/systemd/system
units='nac-doomd.service nac-doom-overlay.service'
[ "$(id -u)" = 0 ]
[ ! -L "$base" ] && [ -f "$base/.standalone" ] || exit 1
for u in $units; do
    [ ! -L "$etc/$u" ] && cmp "$base/system/$u" "$etc/$u" || exit 1
done
for u in $units; do systemctl stop "$u"; done
sh "$base/system/overlay.sh" stop
for u in $units; do systemctl disable "$u"; done
for u in $units; do rm -f "$etc/$u"; done
systemctl daemon-reload
rm -rf "$base"
echo 'Removed. Reboot to clear any cached QML.'

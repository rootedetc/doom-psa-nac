#!/bin/sh
set -eu
rm -f state/enabled state/requested
app=/opt/nac-doom
units=/etc/systemd/system
wants=$units/oip-cpi-mandatory.target.wants
target=$(pwd -P)/payload
owned() {
    [ -L "$2" ] && [ "$(readlink "$2")" = "$1" ]
}
for unit in nac-doomd.service nac-doom-overlay.service; do
    if owned "$target/system/$unit" "$units/$unit"; then
        if systemctl is-active --quiet "$unit"; then systemctl stop "$unit"; fi
        if owned "$units/$unit" "$wants/$unit"; then rm "$wants/$unit"; fi
        rm "$units/$unit"
    fi
done
if owned "$target" "$app"; then rm "$app"; fi

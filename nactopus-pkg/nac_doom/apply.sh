#!/bin/sh
set -eu
test -f state/requested || exit 0
case ${NACTOPUS_CONFIG:-} in /*) ;; *) exit 1 ;; esac
test -s "$NACTOPUS_CONFIG"
umask 022
trap 'rm -f state/settings.tmp' EXIT
cat "$NACTOPUS_CONFIG" > state/settings.tmp
mv -f state/settings.tmp state/settings.json
app=/opt/nac-doom
target=$(pwd -P)/payload
units=/etc/systemd/system
wants=$units/oip-cpi-mandatory.target.wants
ensure_link() {
    if [ -L "$2" ]; then
        test "$(readlink "$2")" = "$1"
    else
        test ! -e "$2"
        ln -s "$1" "$2"
    fi
}
ensure_link "$target" "$app"
mkdir -p "$wants"
for unit in nac-doom-overlay.service nac-doomd.service; do
    test -s "$target/system/$unit"
    ensure_link "$target/system/$unit" "$units/$unit"
    ensure_link "$units/$unit" "$wants/$unit"
done
touch state/enabled

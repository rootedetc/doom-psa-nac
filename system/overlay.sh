#!/bin/sh
set -eu
pages=/opt/nac-doom/pages
name=INTERNET_0006SkinLogic.qml
place=Conn/Internet/qml/InternetHMILib/$name
target=/mnt/mmc_ovip/media/datastore/ui/HMIApplications/$place
source=$pages/$name
stock=0a06510926c00a3d4c36e57f58a03e47
digest() {
    result=$(md5sum "$1") || return 1
    printf '%s\n' "${result%% *}"
}
mounted() { grep -Fq " $target " /proc/mounts; }
detach() {
    mounted || return 0
    [ "$source" -ef "$target" ] || return 1
    umount "$target" || umount -l "$target"
}
case ${1:-} in
    stop) detach; exit 0 ;;
    start|check) ;;
    *) exit 2 ;;
esac
i=0
while [ ! -f "$target" ] && [ "$i" -lt 10 ]; do
    sleep 1
    i=$((i+1))
done
changed=$(digest "$source")
[ "$(cat "$pages/pages.txt")" = "$stock $changed $place $name InternetApplication ovip-sys-conn-internet-app" ]
[ "$changed" != "$stock" ]
if mounted; then
    [ "$source" -ef "$target" ] && [ "$(digest "$target")" = "$changed" ] || exit 1
    exit 0
fi
[ "$(digest "$target")" = "$stock" ]
[ "$1" = start ] || exit 0
trap 'detach' EXIT
trap 'exit 1' HUP INT TERM
mount -o bind "$source" "$target"
mounted && [ "$source" -ef "$target" ] && [ "$(digest "$target")" = "$changed" ] || exit 1
trap - EXIT HUP INT TERM

#!/bin/sh
set -eu
umask 022
test -s payload/bin/nac-doom
chmod 755 payload/bin/nac-doom
if [ -f payload/system/is-parked ]; then chmod 755 payload/system/is-parked; fi
test -s payload/qml/DoomApp.qml
mkdir -p state
sh ./disable.sh

#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
packer=${NACTOPUS_PACKER:-/Users/marko/Documents/Nactopus/tools/pack_pkg.py}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
pkg=$stage/nac_doom
mkdir "$pkg"
cp nactopus-pkg/nac_doom/*.sh nactopus-pkg/nac_doom/manifest.json "$pkg/"
p=$pkg/payload
mkdir -p "$p/bin" "$p/qml" "$p/icons" "$p/system" "$p/wad" dist
cp dist/bin/nac-doom-armv7 "$p/bin/nac-doom"
chmod 755 "$p/bin/nac-doom" "$pkg"/*.sh
cp -R qml/. "$p/qml/"
cp -R system/. "$p/system/"
cp system/nac-doom.conf "$p/"
cp -R "${NAC_DOOM_PAGES:-pages}" "$p/pages"
test -s "$p/pages/pages.txt"
test -s "$p/pages/INTERNET_0006SkinLogic.qml"
cp -R nactopus-pkg/nac_doom/payload/icons/. "$p/icons/"
python3 tools/make_icons.py "$p/icons"
if [ -d icons ]; then cp -R icons/. "$p/icons/"; fi
for wad in wad/doom1.wad wad/freedoom1.wad; do
    if [ -f "$wad" ]; then cp "$wad" "$p/wad/"; fi
done
python3 "$packer" "$pkg" dist/nac_doom-1.0.0.tar.gz

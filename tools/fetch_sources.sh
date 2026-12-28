#!/usr/bin/env bash
# fetch_sources.sh - Fetches upstream doomgeneric and optional Freedoom Phase 1 WAD.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/third_party" "$ROOT/wad"

if [ ! -d "$ROOT/third_party/doomgeneric" ]; then
    echo "[fetch] Cloning ozkl/doomgeneric..."
    git clone --depth 1 https://github.com/ozkl/doomgeneric.git "$ROOT/third_party/doomgeneric"
else
    echo "[fetch] doomgeneric already present."
fi

if [ ! -f "$ROOT/wad/doom1.wad" ] && [ ! -f "$ROOT/wad/freedoom1.wad" ]; then
    echo ""
    echo "WAD file needed in $ROOT/wad/:"
    echo "  - Drop official shareware doom1.wad into $ROOT/wad/doom1.wad"
    echo "  - OR download Freedoom Phase 1 (freedoom1.wad) from https://freedoom.github.io/"
fi

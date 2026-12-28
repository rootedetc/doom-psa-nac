#!/usr/bin/env bash
# build.sh [nac|pc] - Cross-compiles nac-doom for PSA NAC (ARMv7 Cortex-A9 static musl)
# or for the host PC for local testing.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DG_DIR="$ROOT/third_party/doomgeneric/doomgeneric"
OUT_DIR="$ROOT/dist/bin"
mkdir -p "$OUT_DIR"

if [ ! -d "$DG_DIR" ]; then
    echo "Missing doomgeneric sources at $DG_DIR" >&2
    echo "Run: ./tools/fetch_sources.sh" >&2
    exit 1
fi

# Core doomgeneric C sources (excluding platform-specific backends)
SRCS=()
for f in "$DG_DIR"/*.c; do
    base="$(basename "$f")"
    case "$base" in
        doomgeneric_xlib.c|doomgeneric_sdl.c|doomgeneric_win.c|doomgeneric_soso.c|doomgeneric_emscripten.c|doomgeneric_allegro.c|doomgeneric_linuxvt.c|i_sdlmusic.c|i_sdlsound.c|i_allegromusic.c|i_allegrosound.c)
            continue
            ;;
    esac
    SRCS+=("$f")
done
SRCS+=("$ROOT/src/doomgeneric_nac.c")

COMMON_FLAGS=(
    -O2
    -Wall
    -Wno-unused-parameter
    -Wno-unused-variable
    -Wno-unused-function
    -Wno-sign-compare
    -DDOOMGENERIC_RESX=320
    -DDOOMGENERIC_RESY=200
    -I"$DG_DIR"
)

build_nac() {
    local out="$OUT_DIR/nac-doom-armv7"
    if command -v zig >/dev/null 2>&1; then
        echo "[build] Compiling static ARMv7 (Cortex-A9 musl) with zig cc..."
        zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -static -s \
            "${COMMON_FLAGS[@]}" "${SRCS[@]}" -lm -o "$out"
    elif command -v arm-linux-gnueabihf-gcc >/dev/null 2>&1; then
        echo "[build] Compiling static ARMv7 with arm-linux-gnueabihf-gcc..."
        arm-linux-gnueabihf-gcc -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -static -s \
            "${COMMON_FLAGS[@]}" "${SRCS[@]}" -lm -o "$out"
    else
        echo "Error: install zig (recommended: 'brew install zig') or arm-linux-gnueabihf-gcc" >&2
        exit 1
    fi
    ls -lh "$out"
}

build_pc() {
    local out="$OUT_DIR/nac-doom-pc"
    local cc="${CC:-cc}"
    echo "[build] Compiling host PC test binary with $cc..."
    "$cc" "${COMMON_FLAGS[@]}" "${SRCS[@]}" -lm -o "$out"
    ls -lh "$out"
}

for target in "${@:-nac}"; do
    case "$target" in
        nac) build_nac ;;
        pc)  build_pc ;;
        *)   echo "Usage: $0 [nac|pc]" >&2; exit 1 ;;
    esac
done

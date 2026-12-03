#!/usr/bin/env bash
# Regenerates the platform icon files from icons/app.svg:
#   packaging/macos/Phosphor.icns   (macOS app bundle)
#   packaging/png/phosphor-<n>.png  (Linux desktop entry, docs)
# Run after changing icons/app.svg, then commit the results.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_PREFIX="$(brew --prefix qt)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# Build the small renderer once.
cmake -S "$ROOT/tools" -B "$WORK/tools" -G Ninja -DCMAKE_PREFIX_PATH="$QT_PREFIX" >/dev/null
cmake --build "$WORK/tools" >/dev/null
RENDER="$WORK/tools/render_icon"
export QT_QPA_PLATFORM=offscreen

SVG="$ROOT/icons/app.svg"

# macOS: artwork sits inside Apple's icon grid (824 of 1024 px).
SET="$WORK/Phosphor.iconset"
mkdir -p "$SET"
for s in 16 32 128 256 512; do
    "$RENDER" "$SVG" "$SET/icon_${s}x${s}.png" "$s" 0.0977
    "$RENDER" "$SVG" "$SET/icon_${s}x${s}@2x.png" "$((s * 2))" 0.0977
done
iconutil -c icns "$SET" -o "$ROOT/packaging/macos/Phosphor.icns"

# Plain PNGs (no margin) for Linux and documentation.
mkdir -p "$ROOT/packaging/png"
for s in 48 128 256 512; do
    "$RENDER" "$SVG" "$ROOT/packaging/png/phosphor-$s.png" "$s"
done

echo "Icons written to packaging/"

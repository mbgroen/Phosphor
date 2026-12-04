#!/usr/bin/env bash
# Regenerates the platform icon files from icons/app.svg:
#   packaging/macos/Phosphor.icns   (macOS app bundle)
#   packaging/png/phosphor-<n>.png  (Linux desktop entry, docs)
#   packaging/windows/Phosphor.ico  (Windows program and installer icon)
#   packaging/windows/welcome.bmp, header.bmp  (Windows installer pictures)
#   packaging/macos/dmg-background.tiff  (behind the icons in the macOS disk image)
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

# Windows: one .ico with every size Explorer and the taskbar ask for (PNG-compressed entries).
mkdir -p "$ROOT/packaging/windows" "$WORK/ico"
for s in 16 20 24 32 40 48 64 96 128 256; do
    "$RENDER" "$SVG" "$WORK/ico/$s.png" "$s"
done
python3 - "$WORK/ico" "$ROOT/packaging/windows/Phosphor.ico" <<'PY'
import os, struct, sys
sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
images = [open(os.path.join(sys.argv[1], '%d.png' % s), 'rb').read() for s in sizes]
offset = 6 + 16 * len(sizes)
out = struct.pack('<HHH', 0, 1, len(sizes))
for s, data in zip(sizes, images):
    out += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(data), offset)
    offset += len(data)
open(sys.argv[2], 'wb').write(out + b''.join(images))
PY
"$WORK/tools/render_installer_art" "$SVG" "$ROOT/packaging/windows"

# The disk image background, 1x and Retina in one TIFF. Drawn on the normal
# (Cocoa) platform so it uses the system font.
QT_QPA_PLATFORM=cocoa "$WORK/tools/render_dmg_background" "$WORK"
tiffutil -cathidpicheck "$WORK/dmg-background.png" "$WORK/dmg-background@2x.png" \
    -out "$ROOT/packaging/macos/dmg-background.tiff" >/dev/null

echo "Icons written to packaging/"

#!/usr/bin/env bash
# Builds Phosphor and packs it into a self-contained Phosphor.app + .dmg.
# Everything the app needs (Qt, libvncclient, OpenSSL, qtkeychain, …) is
# copied into the bundle, so it runs on a Mac with nothing else installed.
#
#   scripts/package-macos.sh            # Release build into dist/
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-release"
DIST="$ROOT/dist"
QT_PREFIX="$(brew --prefix qt)"
KEYCHAIN_PREFIX="$(brew --prefix qtkeychain)"

# spice-client-glib for SPICE, built without GTK (scripts/build-spice.sh).
SPICE_PREFIX="${PHOSPHOR_SPICE_PREFIX:-$ROOT/build-deps/spice}"
export PKG_CONFIG_PATH="$SPICE_PREFIX/lib/pkgconfig:$SPICE_PREFIX/share/pkgconfig:$(brew --prefix openssl@4)/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
if ! pkg-config --exists spice-client-glib-2.0; then
    "$ROOT/scripts/build-spice.sh" "$SPICE_PREFIX"
fi

cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DPHOSPHOR_SELF_UPDATE=ON \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX;$KEYCHAIN_PREFIX"
cmake --build "$BUILD"

rm -rf "$DIST"
mkdir -p "$DIST"
cp -R "$BUILD/Phosphor.app" "$DIST/"
APP="$DIST/Phosphor.app"

# Qt frameworks, QML modules and plugins, plus every non-system dylib they use.
"$QT_PREFIX/bin/macdeployqt" "$APP" -qmldir="$ROOT/qml" -always-overwrite

# macdeployqt's qt.conf merges in the build machine's Qt paths; replace it
# so the app only ever looks inside its own bundle.
cat > "$APP/Contents/Resources/qt.conf" <<'EOF'
[Paths]
Plugins = PlugIns
QmlImports = Resources/qml
EOF

# Plugins we don't use that drag in extra Homebrew libraries (QtPdf, …).
rm -f "$APP"/Contents/PlugIns/imageformats/libqpdf.dylib

# OpenSSL's "legacy" module (DES, for VNC passwords) is loaded at run time
# from a folder, so macdeployqt doesn't see it. Phosphor points OpenSSL at
# PlugIns/ossl-modules when that folder exists.
crypto=$(otool -L "$BUILD/Phosphor.app/Contents/MacOS/Phosphor" | awk '/libcrypto/{print $1; exit}')
legacy="$(dirname "$crypto")/ossl-modules/legacy.dylib"
[[ -f "$legacy" ]] || { echo "error: no OpenSSL legacy module at $legacy" >&2; exit 1; }
mkdir -p "$APP/Contents/PlugIns/ossl-modules"
cp "$legacy" "$APP/Contents/PlugIns/ossl-modules/legacy.dylib"
chmod u+w "$APP/Contents/PlugIns/ossl-modules/legacy.dylib"
install_name_tool -id "@executable_path/../PlugIns/ossl-modules/legacy.dylib" \
    "$APP/Contents/PlugIns/ossl-modules/legacy.dylib"
otool -L "$APP/Contents/PlugIns/ossl-modules/legacy.dylib" | awk 'NR>1 && /libcrypto/{print $1}' | while read -r dep; do
    install_name_tool -change "$dep" "@executable_path/../Frameworks/$(basename "$dep")" \
        "$APP/Contents/PlugIns/ossl-modules/legacy.dylib"
done

# Give every bundled library an install name inside the bundle (macdeployqt
# rewrites the references but leaves each framework's own ID pointing at
# Homebrew; harmless at runtime, but it hides real problems in the check below).
while IFS= read -r lib; do
    rel="${lib#"$APP/Contents/Frameworks/"}"
    install_name_tool -id "@executable_path/../Frameworks/$rel" "$lib" 2>/dev/null || true
done < <(find "$APP/Contents/Frameworks" -type f \( -name "*.dylib" -o -path "*.framework/Versions/A/*" \) -print \
         | while read -r f; do file "$f" | grep -q "Mach-O" && echo "$f"; done)

# Safety net: any Mach-O file still pointing at Homebrew is a missing dependency.
leftovers=$(find "$APP" -type f -print0 | xargs -0 file | grep "Mach-O" | cut -d: -f1 \
    | tr '\n' '\0' | xargs -0 otool -L 2>/dev/null | grep -E "/opt/homebrew|/usr/local/(opt|Cellar)|$SPICE_PREFIX" || true)
if [[ -n "$leftovers" ]]; then
    echo "error: the bundle still references libraries outside the app:" >&2
    echo "$leftovers" >&2
    exit 1
fi

# The oldest macOS the app runs on is the newest minimum among the bundled
# binaries (Homebrew builds for the macOS it runs on); say so in Info.plist.
minos=$(find "$APP" -type f -print0 | xargs -0 file | grep "Mach-O" | cut -d: -f1 | while read -r f; do
            otool -l "$f" | awk '/LC_BUILD_VERSION/{b=1} b && /minos/{print $2; b=0}'; done | sort -V | tail -1)
/usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion ${minos:-13.0}" "$APP/Contents/Info.plist"
echo "Runs on macOS ${minos:-13.0} or later"

# Sign the bundle. With the "Phosphor Code Signing" certificate (in the
# Keychain, or named in PHOSPHOR_SIGN_IDENTITY), every release carries the
# same signature, so the Keychain keeps trusting Phosphor after an update.
# Without it, an ad-hoc signature (macOS asks again after each update).
# See packaging/macos/SIGNING.md.
IDENTITY="${PHOSPHOR_SIGN_IDENTITY:-}"
if [[ -z "$IDENTITY" ]] && security find-identity -p codesigning | grep -q '"Phosphor Code Signing"'; then
    IDENTITY="Phosphor Code Signing"
fi
codesign --force --deep --sign "${IDENTITY:--}" "$APP"
echo "Signed as: ${IDENTITY:-ad-hoc}"
codesign --display --requirements - "$APP" 2>&1 | grep designated || true

# The disk image: the app, a link to Applications and a background with an
# arrow between them (packaging/macos/dmg_settings.py). dmgbuild writes the
# Finder layout itself; it's installed into a private Python environment.
VENV="$BUILD/dmgbuild-venv"
if [[ ! -x "$VENV/bin/dmgbuild" ]]; then
    python3 -m venv "$VENV"
    "$VENV/bin/pip" install --quiet --disable-pip-version-check "dmgbuild==2.0.0"
fi
VERSION=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" "$APP/Contents/Info.plist")
"$VENV/bin/dmgbuild" -s "$ROOT/packaging/macos/dmg_settings.py" \
    -D app="$APP" -D resources="$ROOT/packaging/macos" \
    "Phosphor" "$DIST/Phosphor-$VERSION-macOS-$(uname -m).dmg"

echo "Done:"
ls -lh "$DIST"

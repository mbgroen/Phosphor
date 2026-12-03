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

cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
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
    | tr '\n' '\0' | xargs -0 otool -L 2>/dev/null | grep -E "/opt/homebrew|/usr/local/(opt|Cellar)" || true)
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

# Ad-hoc signature so macOS will run the modified bundle. Replace "-" with a
# Developer ID identity (and notarize) for public releases.
codesign --force --deep --sign - "$APP"

VERSION=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" "$APP/Contents/Info.plist")
hdiutil create -volname "Phosphor" -srcfolder "$APP" -ov -format UDZO \
    "$DIST/Phosphor-$VERSION-macOS-$(uname -m).dmg" >/dev/null

echo "Done:"
ls -lh "$DIST"

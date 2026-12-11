#!/bin/bash
# Builds Phosphor and packs it into a self-contained AppImage.
#
#   scripts/build-linux-deps.sh /opt/phosphor-deps     (once)
#   scripts/package-linux.sh [deps prefix]             -> dist/Phosphor-<version>-linux-<arch>.AppImage
set -euo pipefail
cd "$(dirname "$0")/.."

DEPS=${1:-/opt/phosphor-deps}
LINUXDEPLOY_VERSION=1-alpha-20251107-1
LINUXDEPLOY_QT_VERSION=1-alpha-20250213-1
ARCH=$(uname -m)
VERSION=$(sed -n 's/^project(Phosphor VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
TOOLS=build-linux/tools
APPDIR=build-linux/AppDir

export PATH="$DEPS/tools/bin:$PATH"   # the newer CMake from build-linux-deps.sh
export PKG_CONFIG_PATH="$DEPS/lib/pkgconfig:$DEPS/lib/$(gcc -dumpmachine)/pkgconfig:$DEPS/share/pkgconfig"
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DPHOSPHOR_SELF_UPDATE=ON -DCMAKE_PREFIX_PATH="$DEPS" \
    -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_RPATH="$DEPS/lib"
cmake --build build-linux -j "$(nproc)"

rm -rf "$APPDIR"
DESTDIR="$PWD/$APPDIR" cmake --install build-linux
install -Dm644 packaging/linux/phosphor.desktop "$APPDIR/usr/share/applications/phosphor.desktop"
install -Dm644 packaging/linux/phosphor-mime.xml "$APPDIR/usr/share/mime/packages/phosphor.xml"
for size in 48 128 256 512; do
    install -Dm644 "packaging/png/phosphor-$size.png" "$APPDIR/usr/share/icons/hicolor/${size}x${size}/apps/phosphor.png"
done

mkdir -p "$TOOLS"
get() { [ -x "$TOOLS/$2" ] || { curl -fsSL "$1" -o "$TOOLS/$2"; chmod +x "$TOOLS/$2"; }; }
get "https://github.com/linuxdeploy/linuxdeploy/releases/download/$LINUXDEPLOY_VERSION/linuxdeploy-$ARCH.AppImage" linuxdeploy
get "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/$LINUXDEPLOY_QT_VERSION/linuxdeploy-plugin-qt-$ARCH.AppImage" linuxdeploy-plugin-qt-$ARCH.AppImage

export APPIMAGE_EXTRACT_AND_RUN=1           # no FUSE needed (containers, CI)
export QMAKE="$DEPS/bin/qmake"
export QML_SOURCES_PATHS="$PWD/qml"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
export EXTRA_QT_MODULES="svg"
export LD_LIBRARY_PATH="$DEPS/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LDAI_OUTPUT="Phosphor-$VERSION-linux-$ARCH.AppImage"
export PATH="$PWD/$TOOLS:$PATH"
# OpenSSL's "legacy" module (DES, for VNC passwords) is loaded at run time
# from a folder; Phosphor points OpenSSL at usr/lib/ossl-modules. The bundled
# libcrypto is the one the module was built for.
crypto=$(ldd build-linux/Phosphor | awk '/libcrypto/{print $3; exit}')
legacy="$(dirname "$crypto")/ossl-modules/legacy.so"
[ -f "$legacy" ] || { echo "error: no OpenSSL legacy module at $legacy" >&2; exit 1; }
mkdir -p build-linux/AppDir/usr/lib/ossl-modules
cp "$legacy" build-linux/AppDir/usr/lib/ossl-modules/
(cd build-linux && linuxdeploy --appdir AppDir \
    --desktop-file AppDir/usr/share/applications/phosphor.desktop \
    --icon-file "$OLDPWD/packaging/png/phosphor-256.png" --icon-filename phosphor \
    --plugin qt --output appimage)
mkdir -p dist
mv "build-linux/$LDAI_OUTPUT" dist/
echo "Done: dist/$LDAI_OUTPUT"

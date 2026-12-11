#!/bin/bash
# Builds Phosphor on Windows and makes a self-contained installer.
# Run in an MSYS2 UCRT64 shell with the packages from the README installed:
#
#   scripts/package-windows.sh   -> dist/Phosphor-<version>-windows-x64-setup.exe
#                                   dist/Phosphor-<version>-windows-x64-portable.zip
#
# Everything the program loads (Qt, FreeRDP, libssh, OpenSSL, the C++
# runtime, …) is copied next to Phosphor.exe, so nothing has to be installed
# on the target computer.
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION=$(sed -n 's/^project(Phosphor VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
PREFIX=${MINGW_PREFIX:-/ucrt64}
STAGE=build-windows/stage

# MSYS2's vterm.pc names its folders as MSYS paths (/ucrt64/include), which
# the native CMake can't use: give it a copy with Windows paths.
mkdir -p build-windows/pkgconfig
sed -E "s#$PREFIX(/|\$)#$(cygpath -m "$PREFIX")\1#g" "$PREFIX/lib/pkgconfig/vterm.pc" > build-windows/pkgconfig/vterm.pc
export PKG_CONFIG_PATH="$PWD/build-windows/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

cmake -S . -B build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DPHOSPHOR_SELF_UPDATE=ON
cmake --build build-windows -j "$(nproc)"

rm -rf "$STAGE"
mkdir -p "$STAGE"
cp build-windows/Phosphor.exe "$STAGE/"
strip "$STAGE/Phosphor.exe"

# Qt libraries, plugins and the QML modules the interface imports.
"$PREFIX/bin/windeployqt6.exe" --release --qmldir qml --no-translations --no-system-d3d-compiler \
    --no-opengl-sw --compiler-runtime "$STAGE/Phosphor.exe"

# OpenSSL's "legacy" module (DES, for VNC passwords) is loaded at run time
# from a folder; Phosphor points OpenSSL at ossl-modules next to the program.
mkdir -p "$STAGE/ossl-modules"
cp "$PREFIX/lib/ossl-modules/legacy.dll" "$STAGE/ossl-modules/"

# Every other DLL from MSYS2 that the program or a plugin needs, recursively.
copy_deps() {
    local changed=1
    while [ $changed = 1 ]; do
        changed=0
        while IFS= read -r dll; do
            local name
            name=$(basename "$dll")
            if [ ! -e "$STAGE/$name" ]; then
                cp "$dll" "$STAGE/"
                changed=1
            fi
        done < <(find "$STAGE" -iname '*.exe' -o -iname '*.dll' | while read -r f; do
                     ldd "$f" 2>/dev/null; done | awk '{print $3}' | grep -i "^$PREFIX/bin/" | sort -u)
    done
}
copy_deps

# Check: nothing may still come from MSYS2.
if find "$STAGE" -iname '*.exe' -o -iname '*.dll' | while read -r f; do ldd "$f" 2>/dev/null; done \
        | awk '{print $3}' | grep -qi "^$PREFIX/"; then
    echo "error: some libraries would still load from $PREFIX" >&2
    exit 1
fi
echo "Staged $(find "$STAGE" -type f | wc -l) files"

mkdir -p dist
rm -f "dist/Phosphor-$VERSION-windows-x64-portable.zip"
(cd "$STAGE" && zip -qr "../../dist/Phosphor-$VERSION-windows-x64-portable.zip" .)

makensis -V2 -DVERSION="$VERSION" -DSOURCE="$(cygpath -w "$PWD/$STAGE")" \
    -DOUTFILE="$(cygpath -w "$PWD/dist/Phosphor-$VERSION-windows-x64-setup.exe")" packaging/windows/installer.nsi
echo "Done: dist/Phosphor-$VERSION-windows-x64-setup.exe"

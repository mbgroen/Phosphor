#!/bin/bash
# Builds Phosphor's Linux dependencies on Ubuntu 22.04, so the AppImage made
# from them runs on any distribution from 2022 on (glibc 2.35+).
#
#   scripts/build-linux-deps.sh [prefix]      (default: /opt/phosphor-deps)
#   scripts/build-linux-deps.sh --system-packages-only   (just the apt packages,
#                                             e.g. when <prefix> came from a cache)
#
# Qt comes from qt.io (through aqtinstall); FreeRDP, libssh, libvterm,
# LibVNCServer, QtKeychain and spice-client-glib are built from pinned source
# releases, because Ubuntu 22.04's versions are too old or missing. Everything lands in <prefix>.
set -euo pipefail

ONLY_SYSTEM=0
[ "${1:-}" = --system-packages-only ] && { ONLY_SYSTEM=1; shift; }
PREFIX=${1:-/opt/phosphor-deps}
QT_VERSION=6.12.1
FREERDP_VERSION=3.34.1
LIBSSH_VERSION=0.12.2
LIBVTERM_VERSION=0.3.3
LIBVNC_VERSION=0.9.15
QTKEYCHAIN_VERSION=0.18.0

JOBS=$(nproc)
SRC=$(mktemp -d)
trap 'rm -rf "$SRC"' EXIT
SUDO=$([ "$(id -u)" = 0 ] && echo "" || echo sudo)

$SUDO apt-get update
# GitHub's Ubuntu 22.04 image ships libunwind-14-dev, which conflicts with the
# libunwind-dev that libgstreamer1.0-dev needs.
if dpkg -s libunwind-14-dev > /dev/null 2>&1; then $SUDO apt-get remove -y libunwind-14-dev; fi
$SUDO apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config libtool-bin curl ca-certificates file git python3-pip python3-venv \
    libssl-dev libsodium-dev zlib1g-dev libjpeg-turbo8-dev libpng-dev liblzo2-dev libgcrypt20-dev \
    libavcodec-dev libavutil-dev libswscale-dev libswresample-dev \
    libpulse-dev libasound2-dev libcups2-dev libsecret-1-dev libglib2.0-dev libkrb5-dev libcjson-dev libusb-1.0-0-dev \
    libgl-dev libegl-dev libxkbcommon-dev libxkbcommon-x11-dev libfontconfig1-dev libfreetype-dev \
    libx11-xcb1 libxcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 \
    libxcb-render-util0 libxcb-shape0 libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 libxcb-glx0 \
    libwayland-dev libdbus-1-3 libfuse2 \
    libjson-glib-dev libpixman-1-dev libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    libopus-dev liblz4-dev linux-libc-dev libsoup-3.0-dev libxml2-dev gettext
[ $ONLY_SYSTEM = 1 ] && exit 0

mkdir -p "$PREFIX"
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:$PREFIX/lib/$(gcc -dumpmachine)/pkgconfig:$PREFIX/share/pkgconfig"
export CMAKE_PREFIX_PATH="$PREFIX"

# Qt
case $(uname -m) in
    x86_64) QT_HOST=linux; QT_ARCH=linux_gcc_64; QT_DIR=gcc_64 ;;
    aarch64) QT_HOST=linux_arm64; QT_ARCH=linux_gcc_arm64; QT_DIR=gcc_arm64 ;;
    *) echo "unsupported architecture $(uname -m)"; exit 1 ;;
esac
# Tools: aqtinstall for Qt, and a CMake new enough for it (22.04 has 3.22,
# Qt 6.12 needs 3.25). They live in the prefix so package-linux.sh finds them.
python3 -m venv "$PREFIX/tools"
"$PREFIX/tools/bin/pip" install -q aqtinstall==3.3.0 cmake==3.31.6
export PATH="$PREFIX/tools/bin:$PATH"
"$PREFIX/tools/bin/aqt" install-qt "$QT_HOST" desktop "$QT_VERSION" "$QT_ARCH" -m qtserialport qtmultimedia -O "$SRC/qt"
cp -a "$SRC/qt/$QT_VERSION/$QT_DIR/." "$PREFIX/"
# Qt Multimedia brings its own FFmpeg (a newer one than the system's). Its
# plugin needs only the versioned files; without the unversioned links,
# FreeRDP keeps building against the system FFmpeg whose headers it sees.
rm -f "$PREFIX"/lib/lib{avcodec,avformat,avutil,swresample,swscale}.so

fetch() { # url, directory name
    curl -fsSL "$1" -o "$SRC/archive"
    mkdir -p "$SRC/$2"
    tar -xf "$SRC/archive" -C "$SRC/$2" --strip-components=1
    rm "$SRC/archive"
}
cmake_build() { # source dir, cmake options...
    local dir=$1; shift
    cmake -S "$SRC/$dir" -B "$SRC/$dir/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$PREFIX" "$@"
    cmake --build "$SRC/$dir/build" -j "$JOBS"
    cmake --install "$SRC/$dir/build"
}

# libvterm
fetch "https://www.leonerd.org.uk/code/libvterm/libvterm-$LIBVTERM_VERSION.tar.gz" libvterm
make -C "$SRC/libvterm" -j "$JOBS" PREFIX="$PREFIX" LIBDIR="$PREFIX/lib" install

# libssh
fetch "https://www.libssh.org/files/${LIBSSH_VERSION%.*}/libssh-$LIBSSH_VERSION.tar.xz" libssh
cmake_build libssh -DWITH_EXAMPLES=OFF -DUNIT_TESTING=OFF -DWITH_GSSAPI=OFF -DWITH_SERVER=OFF

# LibVNCServer (only the client library is used)
fetch "https://github.com/LibVNC/libvncserver/archive/refs/tags/LibVNCServer-$LIBVNC_VERSION.tar.gz" libvnc
cmake_build libvnc -DWITH_EXAMPLES=OFF -DWITH_TESTS=OFF -DWITH_GTK=OFF -DWITH_SDL=OFF -DWITH_FFMPEG=OFF \
    -DWITH_OPENSSL=ON -DWITH_GNUTLS=OFF -DWITH_GCRYPT=ON -DWITH_SYSTEMD=OFF -DWITH_XCB=OFF

# FreeRDP: the client library and its channels, no client programs or server
fetch "https://github.com/FreeRDP/FreeRDP/releases/download/$FREERDP_VERSION/freerdp-$FREERDP_VERSION.tar.gz" freerdp
cmake_build freerdp -DWITH_SERVER=OFF -DWITH_SAMPLE=OFF -DWITH_CLIENT=ON -DWITH_CLIENT_SDL=OFF \
    -DWITH_CLIENT_SDL2=OFF -DWITH_CLIENT_SDL3=OFF -DWITH_X11=OFF -DWITH_WAYLAND=OFF -DWITH_PROXY=OFF \
    -DWITH_SHADOW=OFF -DWITH_PLATFORM_SERVER=OFF -DWITH_MANPAGES=OFF -DBUILD_TESTING=OFF \
    -DWITH_FFMPEG=ON -DWITH_DSP_FFMPEG=ON -DWITH_SWSCALE=ON -DWITH_PULSE=ON -DWITH_ALSA=ON -DWITH_OSS=OFF \
    -DWITH_CUPS=ON -DWITH_PCSC=OFF -DWITH_FUSE=OFF -DWITH_KRB5=ON -DWITH_AAD=OFF -DWITH_WEBVIEW=OFF \
    -DCHANNEL_URBDRC=OFF -DWITH_SIMD=ON -DWITH_CJSON_REQUIRED=OFF -DWITH_INTERNAL_RC4=ON -DWITH_INTERNAL_MD4=ON \
    -DWITH_INTERNAL_MD5=ON -DWITH_UNICODE_BUILTIN=ON

# QtKeychain
fetch "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/$QTKEYCHAIN_VERSION.tar.gz" qtkeychain
cmake_build qtkeychain -DBUILD_WITH_QT6=ON -DBUILD_TRANSLATIONS=OFF -DBUILD_TEST_APPLICATION=OFF -DLIBSECRET_SUPPORT=ON

# spice-client-glib, for SPICE (spice-protocol too: 22.04's is too old)
"$(dirname "$0")/build-spice.sh" "$PREFIX"

echo "Dependencies installed in $PREFIX"

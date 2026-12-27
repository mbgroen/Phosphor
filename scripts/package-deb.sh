#!/bin/bash
# Builds Phosphor against Debian 13 "trixie"'s own libraries and packs it as
# phosphor_<version>_<arch>.deb in dist/. Run it on trixie (or in a
# debian:trixie container), as root or after installing the build packages.
#
#   scripts/package-deb.sh [--install-deps]
set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${1:-}" = --install-deps ]; then
    apt-get update -qq
    DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
        ca-certificates g++ cmake ninja-build pkg-config dpkg-dev file \
        qt6-base-dev qt6-declarative-dev qt6-svg-dev qt6-serialport-dev qt6-multimedia-dev \
        freerdp3-dev libwinpr3-dev libssh-dev libvterm-dev libvncserver-dev qtkeychain-qt6-dev \
        libspice-client-glib-2.0-dev libsodium-dev libssl-dev > /dev/null
fi

ARCH=$(dpkg --print-architecture)
VERSION=$(sed -n 's/^project(Phosphor VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
BUILD=build-deb
PKG=$BUILD/pkg

cmake -S . -B $BUILD -G Ninja -DCMAKE_BUILD_TYPE=Release -DPHOSPHOR_DISTRO_PACKAGE=ON \
    -DCMAKE_INSTALL_PREFIX=/usr
cmake --build $BUILD -j "$(nproc)"

rm -rf $PKG
DESTDIR="$PWD/$PKG" cmake --install $BUILD --strip
install -Dm644 packaging/linux/phosphor.desktop $PKG/usr/share/applications/phosphor.desktop
install -Dm644 packaging/linux/phosphor-mime.xml $PKG/usr/share/mime/packages/phosphor.xml
for size in 48 128 256 512; do
    install -Dm644 "packaging/png/phosphor-$size.png" "$PKG/usr/share/icons/hicolor/${size}x${size}/apps/phosphor.png"
done
install -Dm644 icons/app.svg $PKG/usr/share/icons/hicolor/scalable/apps/phosphor.svg
install -Dm644 LICENSE $PKG/usr/share/doc/phosphor/copyright

# The libraries Phosphor is linked with, worked out by dpkg-shlibdeps.
mkdir -p $BUILD/debian
printf 'Source: phosphor\n\nPackage: phosphor\nArchitecture: any\n' > $BUILD/debian/control
SHLIBS=$(cd $BUILD && dpkg-shlibdeps -O pkg/usr/bin/Phosphor | sed -n 's/^shlibs:Depends=//p')
rm -rf $BUILD/debian
[ -n "$SHLIBS" ] || { echo "error: dpkg-shlibdeps found nothing" >&2; exit 1; }

# What it can't see: QML modules and plugins loaded at run time, and OpenSSL's
# "legacy" provider (DES, for VNC passwords).
RUNTIME="qml6-module-qtcore, qml6-module-qtqml, qml6-module-qtqml-models, qml6-module-qtqml-workerscript, \
qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-dialogs, qml6-module-qtquick-layouts, \
qml6-module-qtquick-shapes, qml6-module-qtquick-templates, qml6-module-qtquick-window, \
qml6-module-qt-labs-folderlistmodel, qt6-svg-plugins, qt6-wayland, openssl-provider-legacy, ca-certificates, libsecret-1-0"

mkdir -p $PKG/DEBIAN
cat > $PKG/DEBIAN/control <<CONTROL
Package: phosphor
Version: $VERSION
Architecture: $ARCH
Maintainer: Michiel Groen <mbgroen@users.noreply.github.com>
Installed-Size: $(du -sk --exclude=DEBIAN $PKG | cut -f1)
Depends: $SHLIBS, $(echo "$RUNTIME" | tr -s ' ')
Recommends: gnome-keyring | kwalletmanager, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good
Section: net
Priority: optional
Homepage: https://github.com/mbgroen/Phosphor
Description: Remote desktop client for VNC, RDP, SPICE, SSH and serial
 One connection list for all your machines: VNC, RDP, SPICE, SSH and serial
 consoles, with shared clipboard, file transfer and computers found nearby.
CONTROL
(cd $PKG && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)

mkdir -p dist
DEB=dist/phosphor_${VERSION}_${ARCH}.deb
dpkg-deb --root-owner-group -Zxz --build $PKG "$DEB" > /dev/null
echo "Done: $DEB ($(stat -c %s "$DEB") bytes)"
dpkg-deb -f "$DEB" Depends

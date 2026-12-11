#!/bin/bash
# Builds spice-client-glib (the GTK-free half of spice-gtk) into a prefix, for
# Phosphor's SPICE sessions on macOS and Linux. Windows takes it from MSYS2.
#
#   scripts/build-spice.sh <prefix>
#
# Needs glib, json-glib, gstreamer (core and base), pixman, openssl, libjpeg,
# zlib, opus, lz4, libsoup 3 and libxml2 where pkg-config finds them, plus
# python3 (with venv) and gettext. spice-protocol is built too when the
# system's is too old, and phodav for shared folders (WebDAV). Nothing GTK,
# X11 or USB: Phosphor draws the picture itself, and USB redirection needs
# drivers on macOS and Windows.
set -euo pipefail

PREFIX=${1:?usage: build-spice.sh <prefix>}
SPICE_GTK_VERSION=0.43
SPICE_GTK_SHA256=cee26e5b2d22909f35b40a94398d1e863ca3962ee46494ca97aab206abc3203b
SPICE_PROTOCOL_VERSION=0.14.5
SPICE_PROTOCOL_SHA256=baf58449f6e89d19f475899ad5fb9196fdc46c03cc53233f4e39cf2978f9cff7
PHODAV_VERSION=3.0
PHODAV_SHA256=392ec2d06d50300dcff1ef269a2a985304e29bce3520002fca29f2edc1d138d1

SRC=$(mktemp -d)
trap 'rm -rf "$SRC"' EXIT

fetch() { # url, sha256
    curl -fsSL "$1" -o "$SRC/archive.tar.xz"
    local sum
    if command -v sha256sum > /dev/null; then sum=$(sha256sum "$SRC/archive.tar.xz"); else sum=$(shasum -a 256 "$SRC/archive.tar.xz"); fi
    [ "${sum%% *}" = "$2" ] || { echo "checksum mismatch for $1: ${sum%% *}"; exit 1; }
    tar -xf "$SRC/archive.tar.xz" -C "$SRC"
    rm "$SRC/archive.tar.xz"
}

# The same meson and ninja everywhere, and pyparsing, which spice-common
# needs to generate its protocol code.
python3 -m venv "$SRC/py"
"$SRC/py/bin/pip" install -q "meson==1.8.2" "ninja==1.11.1.4" pyparsing six
export PATH="$SRC/py/bin:$PATH"
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:$PREFIX/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

# spice-protocol (headers only), when the system's is older than spice-gtk needs.
if ! pkg-config --atleast-version="$SPICE_PROTOCOL_VERSION" spice-protocol; then
    fetch "https://www.spice-space.org/download/releases/spice-protocol-$SPICE_PROTOCOL_VERSION.tar.xz" "$SPICE_PROTOCOL_SHA256"
    (cd "$SRC/spice-protocol-$SPICE_PROTOCOL_VERSION" && meson setup build --prefix="$PREFIX" --libdir=lib \
        && meson install -C build)
fi

# phodav: the WebDAV server behind shared folders. Only its library is used;
# the guest-side daemon and service files it also builds stay in $SRC.
fetch "https://download.gnome.org/sources/phodav/$PHODAV_VERSION/phodav-$PHODAV_VERSION.tar.xz" "$PHODAV_SHA256"
(cd "$SRC/phodav-$PHODAV_VERSION" && meson setup build --prefix="$PREFIX" --libdir=lib --buildtype=release \
    -Dgtk_doc=disabled -Davahi=disabled -Dsystemdsystemunitdir="$SRC/unused" -Dudevrulesdir="$SRC/unused" \
    && meson compile -C build && meson install -C build)

fetch "https://www.spice-space.org/download/gtk/spice-gtk-$SPICE_GTK_VERSION.tar.xz" "$SPICE_GTK_SHA256"
cd "$SRC/spice-gtk-$SPICE_GTK_VERSION"
# The display channel includes Linux's drm_fourcc.h for one constant (only
# used for GPU scanouts, which need Linux). Give other systems just that.
if [ ! -f /usr/include/drm/drm_fourcc.h ]; then
    mkdir -p "$SRC/include/drm"
    printf '#pragma once\n#define DRM_FORMAT_MOD_INVALID 0x00ffffffffffffffULL\n' > "$SRC/include/drm/drm_fourcc.h"
    export CFLAGS="${CFLAGS:-} -I$SRC/include"
fi
# GThread coroutines: slower to switch than ucontext but work the same on
# every system, including macOS on Apple silicon where ucontext is deprecated.
meson setup build --prefix="$PREFIX" --libdir=lib --buildtype=release \
    -Dgtk=disabled -Dwayland-protocols=disabled -Dwebdav=enabled -Dusbredir=disabled \
    -Dlibcap-ng=disabled -Dpolkit=disabled -Dintrospection=disabled -Dvapi=disabled \
    -Dsasl=disabled -Dsmartcard=disabled -Degl=disabled -Dgtk_doc=disabled \
    -Dcoroutine=gthread -Dopus=enabled -Dlz4=enabled
meson compile -C build
meson install -C build
echo "spice-client-glib $SPICE_GTK_VERSION installed in $PREFIX"

#!/bin/sh
# Installs a built .deb with apt on a bare Debian 13 "trixie" (no recommended
# packages) and checks that Phosphor starts with every module it needs.
# Run in a fresh debian:trixie container, as root.
#
#   scripts/check-deb.sh dist/phosphor_<version>_<arch>.deb
set -eu
deb=$(realpath "$1")

size=$(stat -c %s "$deb")
[ "$size" -lt 100000000 ] || { echo "error: $deb is $size bytes, the limit is 100 MB" >&2; exit 1; }

apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends "$deb" > /dev/null

log=$(mktemp)
status=0
LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 timeout 10 Phosphor > "$log" 2>&1 || status=$?
cat "$log"
if grep -E "is not installed|unavailable|failed to load|OpenSSL: couldn't" "$log"; then
    echo "error: something is missing from Depends" >&2; exit 1
fi
# timeout's 124 means it was still running: good
[ "$status" = 124 ] || { echo "error: Phosphor exited early ($status)" >&2; exit 1; }
# Loaded at run time, so not seen above.
ls /usr/lib/*/libsecret-1.so.0 /usr/lib/*/qt6/plugins/platforms/libqwayland*.so \
   /usr/lib/*/qt6/plugins/imageformats/libqsvg.so /usr/lib/*/ossl-modules/legacy.so > /dev/null
echo "OK: $(basename "$deb"), $size bytes"

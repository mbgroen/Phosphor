#!/bin/bash
# Losing the VNC server and reconnecting in the same run of the app: the
# server dies and comes back, Reconnect is pressed in the middle of a picture,
# and the remote desktop changes size. Against wayvnc in Docker (its container
# starts wayvnc again when it dies). About a minute.
#
#   docker build -t phosphor-wayvnc-test tests/wayvnc
#   cmake --build build --target phosphor-vnc-reconnect-test
#   tests/vnc_reconnect_test.sh
set -u
cd "$(dirname "$0")/.."
BIN=${BIN:-build/phosphor-vnc-reconnect-test}
TMP=$(mktemp -d)
NAMES="phosphor-reconnect-1 phosphor-reconnect-2 phosphor-reconnect-3 phosphor-reconnect-4"
docker rm -f $NAMES > /dev/null 2>&1
trap 'docker rm -f $NAMES > /dev/null 2>&1; rm -rf "$TMP"' EXIT

IN='export XDG_RUNTIME_DIR=/tmp/xdg WAYLAND_DISPLAY=wayland-1 SWAYSOCK=$(ls /tmp/xdg/sway-ipc* 2>/dev/null)'
for i in 1 2 3 4; do
    docker run -d --rm --name phosphor-reconnect-$i -p 127.0.0.1:592$i:5900 phosphor-wayvnc-test > /dev/null || exit 1
    cat > "$TMP/kill$i" <<X
#!/bin/bash
docker exec phosphor-reconnect-$i bash -c 'for p in /proc/[0-9]*; do [ "\$(cat \$p/comm 2>/dev/null)" = wayvnc ] && kill -9 \${p#/proc/}; done; true'
X
    # Back and forth between a small and a 4K desktop.
    cat > "$TMP/size$i" <<X
#!/bin/bash
docker exec phosphor-reconnect-$i bash -c '$IN; if [ -e /tmp/big ]; then rm /tmp/big; s=1280x800; else touch /tmp/big; s=3840x2160; fi; swaymsg -q output HEADLESS-1 resolution \$s'
X
done
chmod +x "$TMP"/*
sleep 5
# A screen full of changing text, so there is always a picture on its way.
for i in 1 2 3 4; do
    docker exec -d phosphor-reconnect-$i bash -c "$IN; exec foot --fullscreen bash -c 'while :; do head -c 20000 /dev/urandom | base64 -w0; sleep 0.05; done'"
done
"$TMP/size2"
sleep 1

run() { # file, arguments: the test's last line, or how it died
    local file=$1 out code; shift
    out=$("$BIN" "$@" 2> "$TMP/$file.log"); code=$?
    out=$(tail -1 <<< "$out")
    [ $code -gt 128 ] && out="killed by signal $((code - 128)) ($(kill -l $((code - 128)))), after '$out'"
    echo "$out" > "$TMP/$file.out"
}
run relay relay &
run drop   drop  127.0.0.1 5921 tester phosphor-test 10 "$TMP/kill1" &
run press  press 127.0.0.1 5922 tester phosphor-test 60 &
run grow   grow  127.0.0.1 5923 tester phosphor-test 12 "$TMP/size3" &
VNC_SCALING=resize run follow drop 127.0.0.1 5924 tester phosphor-test 10 "$TMP/kill4" &
wait

failures=0
check() {
    local out; out=$(cat "$TMP/$2.out")
    if [ "$out" = ok ]; then echo "PASS $1"; else echo "FAIL $1: $out"; failures=$((failures + 1)); fi
}
check "relay: session ends in the middle of a picture" relay
check "server dies and comes back, 10 times" drop
check "the same, with the desktop following the window" follow
check "reconnect() in the middle of a picture, 60 times" press
check "the remote desktop changes size, 12 times" grow
# Without a trusted certificate the handshake must never start: wayvnc 0.9.1
# doesn't survive clients that hang up halfway through it.
if grep -q "Selected Security Scheme 19" "$TMP"/*.log; then
    echo "FAIL started VeNCrypt although RSA-AES was on offer"; failures=$((failures + 1))
elif grep -q "Selected Security Scheme 129" "$TMP/drop.log"; then
    echo "PASS RSA-AES chosen straight away"
else
    echo "FAIL no sign-in method in the log"; failures=$((failures + 1))
fi
echo
[ $failures = 0 ] && echo "All VNC reconnect tests passed." || echo "$failures test(s) failed."
exit $failures

#!/bin/bash
# Round-trips text and pictures through the RDP clipboard against an xrdp
# server in Docker, using build/phosphor-rdp-clipboard-test.
#
#   docker build -t phosphor-xrdp-test tests/xrdp
#   docker run -d --rm --name phosphor-xrdp -p 127.0.0.1:3391:3389 phosphor-xrdp-test
#   cmake --build build --target phosphor-rdp-clipboard-test
#   tests/rdp_clipboard_test.sh
#
# KEEP_LOG=<file> keeps the session's log.
set -u
here=$(cd "$(dirname "$0")" && pwd)
container=${CONTAINER:-phosphor-xrdp}
bin=${BIN:-$here/../build/phosphor-rdp-clipboard-test}
work=$(mktemp -d)
pid=
trap 'exec 3>&-; [ -n "$pid" ] && kill $pid 2>/dev/null; [ -n "${KEEP_LOG:-}" ] && cp "$work/err" "$KEEP_LOG"; rm -rf "$work"' EXIT
failures=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }
# Run in the remote desktop's X session (display :10); x() has no stdin, xin() passes ours.
x() { docker exec -i -u tester -e DISPLAY=:10 "$container" timeout 5 "$@" < /dev/null; }
xin() { docker exec -i -u tester -e DISPLAY=:10 "$container" "$@"; }
wait_for() { # pattern, seconds
    for _ in $(seq 1 $(($2 * 10))); do grep -q "$1" "$work/out" && return 0; sleep 0.1; done
    return 1
}

python3 "$here/make_test_picture.py" 83 47 "$work/picture.png" "$work/picture.bmp"

mkfifo "$work/in"
"$bin" 127.0.0.1 3391 tester phosphor-test "$work" < "$work/in" > "$work/out" 2> "$work/err" &
pid=$!
exec 3> "$work/in"
wait_for '^connected' 20 || { grep -v '^\[' "$work/err"; echo "FAIL: no connection"; exit 1; }
grep -q 'umask changed' "$work/out" && fail "$(grep -m1 'umask changed' "$work/out")" || pass "file permissions mask kept"
sleep 3 # the desktop and its clipboard helper start after sign-in

# 1. server -> client, text (xrdp 0.9 can't send characters beyond U+FFFF, so no emoji here)
want=$'From the server: ümlauts, €, ✓\nand a second line'
printf '%s' "$want" | xin xclip -selection clipboard -i
if wait_for '^got text' 10; then
    f=$(grep -m1 '^got text' "$work/out" | cut -d' ' -f3)
    [ "$(cat "$f")" == "$want" ] && pass "server text arrived" || fail "server text differs: $(cat "$f")"
else fail "no text from the server"; fi

# 2. client -> server, text (RDP text uses CRLF; xrdp passes it through; no emoji, as above)
want=$'From Phosphor ✓ €\nline two\ttabbed'
printf '%s' "$want" > "$work/mine.txt"
echo "text $work/mine.txt" >&3
sleep 1.5
got=$(x xclip -selection clipboard -o 2>&1 | tr -d '\r')
[ "$got" == "$want" ] && pass "client text arrived" || fail "client text differs: $got"

# 3. server -> client, picture (xrdp converts image/bmp)
docker cp "$work/picture.bmp" "$container:/tmp/picture.bmp" >/dev/null
x xclip -selection clipboard -t image/bmp -i /tmp/picture.bmp
if wait_for '^got image' 10; then
    f=$(grep -m1 '^got image' "$work/out" | cut -d' ' -f3)
    python3 "$here/make_test_picture.py" --compare "$f" "$work/picture.png" \
        && pass "server picture arrived, identical" || fail "server picture differs"
else fail "no picture from the server"; fi

# 4. client -> server, picture
echo "image $work/picture.png" >&3
sleep 1.5
x xclip -selection clipboard -o -t image/bmp > "$work/back.bmp"
python3 "$here/make_test_picture.py" --compare "$work/back.bmp" "$work/picture.png" \
    && pass "client picture arrived, identical" || { fail "client picture differs"; [ -n "${KEEP_LOG:-}" ] && cp "$work/back.bmp" "$KEEP_LOG.bmp"; }

echo quit >&3
wait $pid
pid=
[ $failures -eq 0 ] && echo OK || { echo "$failures failed"; exit 1; }

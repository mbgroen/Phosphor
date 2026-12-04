#!/bin/bash
# Round-trips text and pictures through the RDP clipboard against an xrdp
# server in Docker, using build/phosphor-rdp-clipboard-test.
#
#   docker build -t phosphor-xrdp-test tests/xrdp
#   docker run -d --rm --name phosphor-xrdp --privileged -p 127.0.0.1:3391:3389 phosphor-xrdp-test
#
# --privileged lets xrdp show pasted files through FUSE (test 6); without it
# that test is skipped.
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

# 5. server -> client, files: fetched when the user switches away
x sh -c 'mkdir -p ~/share && head -c 2500000 /dev/urandom > ~/share/remote.bin && echo hi > ~/share/r.txt'
docker exec -u tester -e DISPLAY=:10 "$container" sh -c \
    'printf "file:///home/tester/share/remote.bin\nfile:///home/tester/share/r.txt\n" | timeout 3 xclip -selection clipboard -t text/uri-list -i'
sleep 2
echo fetch >&3
if wait_for '^got files' 20; then
    dir=$(dirname "$(grep -m1 '^got files' "$work/out" | sed 's/^got files //' | cut -f1)")
    want=$(docker exec "$container" md5sum /home/tester/share/remote.bin | cut -d' ' -f1)
    [ "$(md5 -q "$dir/remote.bin" 2>/dev/null || md5sum "$dir/remote.bin" | cut -d' ' -f1)" == "$want" ] \
        && [ "$(cat "$dir/r.txt")" == hi ] && pass "server files arrived, identical" || fail "server files differ"
else fail "no files from the server"; fi

# 6. client -> server, a file (xrdp reads it through its FUSE folder)
head -c 3000000 /dev/urandom > "$work/mine.bin"
echo "files $work/mine.bin" >&3
sleep 2
x xclip -selection clipboard -o -t text/uri-list > /dev/null
p=$(docker exec "$container" pgrep -u tester xrdp-chansrv | head -1)
got=$(docker exec "$container" nsenter -t "$p" -m -S 1001 -G 1001 timeout 60 md5sum /home/tester/thinclient_drives/.clipboard/mine.bin 2>/dev/null | cut -d' ' -f1)
if [ -z "$got" ] && ! docker exec "$container" test -e /dev/fuse; then echo "SKIP: client file (run the container with --privileged)"
else
    [ "$got" == "$(md5 -q "$work/mine.bin" 2>/dev/null || md5sum "$work/mine.bin" | cut -d' ' -f1)" ] \
        && pass "client file arrived, identical" || fail "client file differs or missing"
fi

echo quit >&3
wait $pid
pid=
[ $failures -eq 0 ] && echo OK || { echo "$failures failed"; exit 1; }

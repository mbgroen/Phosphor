#!/bin/bash
# VNC sign-in end to end: Phosphor's VncSession against TigerVNC (every
# RSA-AES type RealVNC Server uses, plus the classic VNC password) and
# wayvnc, both in Docker.
#
#   docker build -t phosphor-vnc-test tests/vnc
#   docker build -t phosphor-wayvnc-test tests/wayvnc
#   docker run -d --rm --name phosphor-vnc -p 127.0.0.1:5901-5905:5901-5905 phosphor-vnc-test
#   docker run -d --rm --name phosphor-wayvnc -p 127.0.0.1:5910:5900 phosphor-wayvnc-test
#   cmake --build build --target phosphor-vnc-auth-test phosphor-eax-test phosphor-ssh-cancel-test
#   tests/vnc_auth_test.sh
set -u
cd "$(dirname "$0")/.."
BIN=${BIN:-build/phosphor-vnc-auth-test}
EAX=${EAX:-build/phosphor-eax-test}
KEYS="${HOME}/Library/Application Support/phosphor-vnc-auth-test"
[ "$(uname)" = Linux ] && KEYS="${XDG_DATA_HOME:-$HOME/.local/share}/phosphor-vnc-auth-test"
failures=0

check() { # name, expected last line, command...
    local name=$1 expect=$2; shift 2
    local out
    out=$("$@" 2>/dev/null | tail -1)
    if [ "$out" = "$expect" ]; then echo "PASS $name"
    else echo "FAIL $name: got '$out', expected '$expect'"; failures=$((failures + 1)); fi
}

echo "== AES-EAX"
if "$EAX" > /tmp/phosphor-eax.txt; then echo "PASS AES-EAX test vectors"; else cat /tmp/phosphor-eax.txt; failures=$((failures + 1)); fi

echo "== TigerVNC"
check "VNC password (control)"          ok "$BIN" 127.0.0.1 5905 tester phosphor
check "RA2, password only"              ok "$BIN" 127.0.0.1 5901 tester phosphor
check "RA2_256, user and password"      ok "$BIN" 127.0.0.1 5902 tester phosphor-test
check "RA2ne, password only"            ok "$BIN" 127.0.0.1 5903 tester phosphor
check "RA2ne_256, user and password"    ok "$BIN" 127.0.0.1 5904 tester phosphor-test
check "RA2_256, wrong password refused" "failed The server did not accept the user name or password." \
    env VNC_EXPECT_FAIL=1 "$BIN" 127.0.0.1 5902 tester wrong

# After too many wrong passwords the server turns everyone away for a while
# (TigerVNC: 5 failures). That must not read as "couldn't reach". Runs on
# the VncAuth server, which nothing after this uses.
for _ in 1 2 3 4 5 6; do env VNC_EXPECT_FAIL=1 "$BIN" 127.0.0.1 5905 tester wrong > /dev/null 2>&1; done
check "locked out after failed sign-ins" \
    "failed 127.0.0.1 is refusing sign-ins for now, after too many failed attempts. Wait a few minutes and try again, or restart its VNC server." \
    env VNC_EXPECT_FAIL=1 "$BIN" 127.0.0.1 5905 tester phosphor

# The clipboard must reach the server intact through the encrypted relay.
# (The test session lasts about 3 seconds and changes its text as it goes.)
"$BIN" 127.0.0.1 5901 tester phosphor > /dev/null 2>&1 &
sleep 2
clip=$(docker exec phosphor-vnc bash -c "DISPLAY=:1 timeout 3 xclip -o -selection clipboard 2>/dev/null | head -c 14")
wait
if [ "$clip" = "phosphor test " ]; then echo "PASS clipboard through RA2"; else echo "FAIL clipboard through RA2: '$clip'"; failures=$((failures + 1)); fi

# "Resize the remote screen to the window": the desktop follows the window,
# also through the encrypted relay, and again when the window changes.
check "resize to the window"            "resized 1280x720" env VNC_RESIZE=1280x720 "$BIN" 127.0.0.1 5903 tester phosphor
check "resize through RA2"              "resized 1600x900" env VNC_RESIZE=1600x900 "$BIN" 127.0.0.1 5901 tester phosphor
check "resize to an odd size (even)"    "resized 1280x720" env VNC_RESIZE=1281x721 "$BIN" 127.0.0.1 5902 tester phosphor-test

# A trusted key isn't asked about again.
rm -rf "$KEYS"
check "trust a server key"              ok env VNC_TRUST=always "$BIN" 127.0.0.1 5903 tester phosphor
first=$("$BIN" 127.0.0.1 5903 tester phosphor 2>/dev/null | head -1)
if [ "$first" != "${first#key }" ]; then echo "FAIL asked again for a trusted key"; failures=$((failures + 1)); else echo "PASS trusted key remembered"; fi
rm -rf "$KEYS"

echo "== Awkward servers"
python3 tests/fake_vnc_server.py idrac 5991 & idrac_pid=$!
python3 tests/fake_vnc_server.py silent 5992 & silent_pid=$!
sleep 1
# Lists "None" first but hangs up when it's chosen: automatic sign-in must
# pick the VNC password instead and ask for it.
check "iDRAC-like server reaches the password" ok \
    env VNC_STOP_AT_CREDENTIALS=1 "$BIN" 127.0.0.1 5991 "" ""
# Cancel while the server says nothing must close the session at once.
check "Cancel while waiting is instant" "cancelled in 0 ms" \
    env VNC_CANCEL_AFTER_MS=1500 "$BIN" 127.0.0.1 5992 x y
# The same for SSH, and for an address that never answers.
SSHCANCEL=${SSHCANCEL:-build/phosphor-ssh-cancel-test}
if [ -x "$SSHCANCEL" ]; then
    check "SSH Cancel, silent server"        "cancelled in 0 ms" "$SSHCANCEL" 127.0.0.1 5992 1500
    check "SSH Cancel, no answer"            "cancelled in 0 ms" "$SSHCANCEL" 10.255.255.1 22 1500
fi
kill $idrac_pid $silent_pid 2>/dev/null; wait $idrac_pid $silent_pid 2>/dev/null

echo "== wayvnc"
# Offers VeNCrypt (self-signed certificate) first, like a Raspberry Pi:
# automatic sign-in has to pass over that and take RSA-AES.
check "RSA-AES listed after VeNCrypt, user and password" ok "$BIN" 127.0.0.1 5910 tester phosphor-test
check "wrong password refused"          "failed The server did not accept the user name or password." \
    env VNC_EXPECT_FAIL=1 "$BIN" 127.0.0.1 5910 tester wrong

# VeNCrypt itself, with wayvnc's self-signed certificate: asked about once,
# then trusted; a different certificate is reported as changed.
rm -rf "$KEYS"
check "VeNCrypt, trust the certificate"  ok env VNC_AUTH=vencrypt VNC_TRUST=always "$BIN" 127.0.0.1 5910 tester phosphor-test
first=$(env VNC_AUTH=vencrypt "$BIN" 127.0.0.1 5910 tester phosphor-test 2>/dev/null | head -1)
if [ "$first" != "${first#key }" ]; then echo "FAIL asked again for a trusted certificate"; failures=$((failures + 1)); else echo "PASS trusted certificate remembered"; fi
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 -subj /CN=other \
    -keyout /dev/null -out "$KEYS/vnc-certificates/127.0.0.1_5910.pem" 2>/dev/null
python3 -c "import json,sys; p=sys.argv[1]; d=json.load(open(p)); d['cert:127.0.0.1:5910'].update(sha256='AA', fingerprint='AA'); json.dump(d, open(p, 'w'))" \
    "$KEYS/vnc-known-keys.json"
changed=$(env VNC_AUTH=vencrypt "$BIN" 127.0.0.1 5910 tester phosphor-test 2>/dev/null | head -1)
case "$changed" in *changed=1*) echo "PASS changed certificate reported";; *) echo "FAIL changed certificate: '$changed'"; failures=$((failures + 1));; esac
check "VeNCrypt, wrong password refused" "failed The server did not accept the user name or password." \
    env VNC_AUTH=vencrypt VNC_EXPECT_FAIL=1 "$BIN" 127.0.0.1 5910 tester wrong

# The remote screen follows the window on wayvnc too (it numbers its screen
# 0), through RSA-AES and through VeNCrypt's TLS.
check "wayvnc resize through RSA-AES"   "resized 1000x700" env VNC_RESIZE=1000x700 "$BIN" 127.0.0.1 5910 tester phosphor-test
check "wayvnc resize through VeNCrypt"  "resized 1100x640" \
    env VNC_AUTH=vencrypt VNC_TRUST=always VNC_RESIZE=1100x640 "$BIN" 127.0.0.1 5910 tester phosphor-test
rm -rf "$KEYS"

echo
[ $failures = 0 ] && echo "All VNC sign-in tests passed." || echo "$failures test(s) failed."
exit $failures

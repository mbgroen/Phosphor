#!/bin/bash
# SPICE end to end, against QEMU virtual machines in Docker.
#
#   tests/spice_test.sh [build-dir]        (default: build)
#
# Starts three QEMU machines that boot into SeaBIOS (no disk needed) and an
# HTTP proxy, then checks with phosphor-spice-test:
#   - a plain display: picture, and Escape reaches the machine
#   - a password: asked for, accepted; a wrong one is refused cleanly
#   - nothing listening: a clear "couldn't reach"
#   - the way Proxmox does it: a .vv file with a one-time password, TLS only,
#     its own certificate authority and host subject, through an HTTP proxy
#   - a .vv file whose certificate authority doesn't match: refused
#   - a self-signed certificate: shown, trusted, remembered; a new one is
#     flagged as changed and can be refused
set -uo pipefail
cd "$(dirname "$0")/.."
BUILD=${1:-build}
WORK=$(mktemp -d)
NET=phosphor-spice-net
docker rm -f phosphor-spice phosphor-spice-pw phosphor-spice-tls phosphor-spice-proxy phosphor-spice-self > /dev/null 2>&1
docker network rm $NET > /dev/null 2>&1
trap 'docker rm -f phosphor-spice phosphor-spice-pw phosphor-spice-tls phosphor-spice-proxy phosphor-spice-self > /dev/null 2>&1; docker network rm $NET > /dev/null 2>&1; rm -rf "$WORK"' EXIT

cmake --build "$BUILD" --target phosphor-spice-test > /dev/null || exit 1
TEST="$BUILD/phosphor-spice-test"

docker build -q -t phosphor-spice - > /dev/null <<'EOF'
FROM alpine:3.22
RUN apk add --no-cache qemu-system-x86_64 qemu-hw-display-qxl qemu-chardev-spice qemu-ui-spice-core tinyproxy
EOF

# A certificate authority and a server certificate for the TLS machine.
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/O=Phosphor Test CA/CN=Phosphor Test CA" \
    -keyout "$WORK/ca-key.pem" -out "$WORK/ca-cert.pem" 2> /dev/null
openssl req -newkey rsa:2048 -nodes -subj "/O=Phosphor Test/CN=spice-vm" \
    -keyout "$WORK/server-key.pem" -out "$WORK/server.csr" 2> /dev/null
openssl x509 -req -in "$WORK/server.csr" -CA "$WORK/ca-cert.pem" -CAkey "$WORK/ca-key.pem" -CAcreateserial \
    -days 2 -out "$WORK/server-cert.pem" 2> /dev/null
mkdir "$WORK/certs" && cp "$WORK/ca-cert.pem" "$WORK/server-cert.pem" "$WORK/server-key.pem" "$WORK/certs/"
chmod 644 "$WORK/certs/"*
# A second authority, to check a wrong one is refused.
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Someone Else" \
    -keyout "$WORK/other-key.pem" -out "$WORK/other-ca.pem" 2> /dev/null

# A self-signed certificate, as libvirt and QEMU set up by hand often have.
selfsigned() { # common name
    mkdir -p "$WORK/self"
    openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=$1" \
        -keyout "$WORK/self/server-key.pem" -out "$WORK/self/server-cert.pem" 2> /dev/null
    cp "$WORK/self/server-cert.pem" "$WORK/self/ca-cert.pem"
    chmod 644 "$WORK/self/"*
}
selfsigned spice-self

docker network create $NET > /dev/null
VM=(-m 64 -vga qxl -usb -device usb-tablet -boot menu=on,splash-time=60000 -display none)
docker run -d --rm --name phosphor-spice --network $NET -p 5930:5930 phosphor-spice qemu-system-x86_64 "${VM[@]}" \
    -spice port=5930,addr=0.0.0.0,disable-ticketing=on > /dev/null
docker run -d --rm --name phosphor-spice-pw --network $NET -p 5931:5931 phosphor-spice qemu-system-x86_64 "${VM[@]}" \
    -object secret,id=sec0,data=Phosphor-test -spice port=5931,addr=0.0.0.0,password-secret=sec0 > /dev/null
docker run -d --rm --name phosphor-spice-tls --network $NET -v "$WORK/certs:/certs:ro" phosphor-spice qemu-system-x86_64 "${VM[@]}" \
    -object secret,id=sec0,data=one-time-ticket \
    -spice tls-port=5932,addr=0.0.0.0,x509-dir=/certs,password-secret=sec0 > /dev/null
start_self() {
    docker rm -f phosphor-spice-self > /dev/null 2>&1
    docker run -d --rm --name phosphor-spice-self --network $NET -p 5933:5933 -v "$WORK/self:/certs:ro" phosphor-spice \
        qemu-system-x86_64 "${VM[@]}" -spice tls-port=5933,addr=0.0.0.0,x509-dir=/certs,disable-ticketing=on > /dev/null
}
start_self
# The proxy is the only way to the TLS machine, as with Proxmox's spiceproxy.
docker run -d --rm --name phosphor-spice-proxy --network $NET -p 3128:3128 --entrypoint sh phosphor-spice -c \
    'printf "Port 3128\nListen 0.0.0.0\nTimeout 600\nLogLevel Error\n" > /tmp/tp.conf && exec tinyproxy -d -c /tmp/tp.conf' > /dev/null
sleep 3

vv() { # file, ca file
    local ca
    ca=$(awk '{printf "%s\\n", $0}' "$2")
    cat > "$1" <<EOF
[virt-viewer]
type=spice
host=phosphor-spice-tls
tls-port=5932
proxy=http://127.0.0.1:3128
password=one-time-ticket
ca=$ca
host-subject=O=Phosphor Test,CN=spice-vm
title=VM 100 (test) - Press SHIFT+F12 to Release Cursor
delete-this-file=1
toggle-fullscreen=shift+f11
EOF
}
vv "$WORK/console.vv" "$WORK/ca-cert.pem"
vv "$WORK/wrong-ca.vv" "$WORK/other-ca.pem"

pass=0; fail=0
check() { # name, expected pattern, command...
    local name=$1 want=$2; shift 2
    local out
    out=$("$@" 2>&1 | grep -v '^\[spice')
    if echo "$out" | grep -qE "$want"; then pass=$((pass + 1)); echo "PASS $name"
    else fail=$((fail + 1)); echo "FAIL $name"; echo "$out" | sed 's/^/    /'; fi
}

check "plain display, keyboard" "key changed=1" "$TEST" 127.0.0.1 5930
check "password asked and accepted" "credentials.*connected|connected" "$TEST" 127.0.0.1 5931 Phosphor-test
check "wrong password refused" "was not accepted" env SPICE_EXPECT_FAIL=1 "$TEST" 127.0.0.1 5931 wrong
check "nothing listening" "Couldn't reach" env SPICE_EXPECT_FAIL=1 "$TEST" 127.0.0.1 5939
check "Proxmox-style .vv (TLS, CA, proxy)" "key changed=1" "$TEST" "$WORK/console.vv"
[ ! -e "$WORK/console.vv" ] && { pass=$((pass + 1)); echo "PASS .vv removed after reading (delete-this-file)"; } \
    || { fail=$((fail + 1)); echo "FAIL .vv still there"; }
check ".vv with the wrong CA refused" "secure connection.*failed" env SPICE_EXPECT_FAIL=1 "$TEST" "$WORK/wrong-ca.vv"

# Certificates the test trusted live here; start without any.
rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/phosphor-spice-test" "$HOME/Library/Application Support/phosphor-spice-test"
check "self-signed certificate shown and trusted" "certificate spice-self changed=0" \
    env SPICE_TLS=1 "$TEST" 127.0.0.1 5933
out=$(env SPICE_TLS=1 "$TEST" 127.0.0.1 5933 2>&1)
if echo "$out" | grep -q "key changed=1" && ! echo "$out" | grep -q "^certificate"; then
    pass=$((pass + 1)); echo "PASS trusted certificate remembered"
else fail=$((fail + 1)); echo "FAIL trusted certificate remembered"; echo "$out" | sed 's/^/    /'; fi
selfsigned spice-reinstalled
start_self
sleep 3
check "new certificate flagged and refused" "certificate spice-reinstalled changed=1" \
    env SPICE_TLS=1 SPICE_DISTRUST=1 SPICE_EXPECT_FAIL=1 "$TEST" 127.0.0.1 5933

echo "$pass passed, $fail failed"
[ $fail = 0 ]

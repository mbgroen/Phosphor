# wayvnc on a headless Sway desktop, for tests/vnc_auth_test.sh, set up the
# way Raspberry Pi OS does it: VeNCrypt with a self-signed certificate listed
# first, then RSA-AES (user name and password), on port 5900.
# When wayvnc dies it is started again, as systemd does (tests/vnc_reconnect_test.sh).
# User "tester", password "phosphor-test".
FROM debian:trixie
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends sway wayvnc foot openssl ca-certificates \
    && rm -rf /var/lib/apt/lists/*
RUN useradd -m -s /bin/bash tester
USER tester
WORKDIR /home/tester
RUN mkdir -p .config/wayvnc && cd .config/wayvnc && openssl genrsa -traditional -out rsa_key.pem 2048 2>/dev/null \
    && openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:secp384r1 -nodes -days 3650 \
         -subj /CN=wayvnc-test -keyout tls_key.pem -out tls_cert.pem 2>/dev/null \
    && printf 'address=0.0.0.0\nport=5900\nenable_auth=true\nusername=tester\npassword=phosphor-test\nrsa_private_key_file=/home/tester/.config/wayvnc/rsa_key.pem\nprivate_key_file=/home/tester/.config/wayvnc/tls_key.pem\ncertificate_file=/home/tester/.config/wayvnc/tls_cert.pem\n' > config
ENV XDG_RUNTIME_DIR=/tmp/xdg WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
CMD ["bash", "-c", "mkdir -p -m 700 $XDG_RUNTIME_DIR && sway & sleep 3; export WAYLAND_DISPLAY=$(ls $XDG_RUNTIME_DIR | grep -m1 '^wayland-[0-9]*$'); swaymsg output HEADLESS-1 resolution 1280x800 bg '#2BD3A2' solid_color; foot & while :; do wayvnc -L debug; sleep 1; done"]

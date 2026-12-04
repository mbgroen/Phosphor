# wayvnc on a headless Sway desktop, for tests/vnc_auth_test.sh. wayvnc's
# RSA-AES sign-in (user name and password) on port 5900.
# User "tester", password "phosphor-test".
FROM debian:trixie
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends sway wayvnc foot openssl ca-certificates \
    && rm -rf /var/lib/apt/lists/*
RUN useradd -m -s /bin/bash tester
USER tester
WORKDIR /home/tester
RUN mkdir -p .config/wayvnc && openssl genrsa -traditional -out .config/wayvnc/rsa_key.pem 2048 2>/dev/null \
    && printf 'address=0.0.0.0\nport=5900\nenable_auth=true\nusername=tester\npassword=phosphor-test\nrsa_private_key_file=/home/tester/.config/wayvnc/rsa_key.pem\n' > .config/wayvnc/config
ENV XDG_RUNTIME_DIR=/tmp/xdg WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
CMD ["bash", "-c", "mkdir -p -m 700 $XDG_RUNTIME_DIR && sway & sleep 3; export WAYLAND_DISPLAY=$(ls $XDG_RUNTIME_DIR | grep -m1 '^wayland-[0-9]*$'); swaymsg output HEADLESS-1 resolution 1280x800 bg '#2BD3A2' solid_color; foot & exec wayvnc -L debug"]

FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      xrdp xorgxrdp fuse3 xterm openbox xclip dbus-x11 x11-xserver-utils ssl-cert \
    && rm -rf /var/lib/apt/lists/*
RUN useradd -m -s /bin/bash tester && echo 'tester:phosphor-test' | chpasswd \
    && adduser xrdp ssl-cert \
    && printf '#!/bin/sh\nexec openbox-session\n' > /etc/xrdp/startwm.sh && chmod +x /etc/xrdp/startwm.sh
EXPOSE 3389
CMD rm -f /var/run/xrdp/*.pid; /usr/sbin/xrdp-sesman && exec /usr/sbin/xrdp --nodaemon

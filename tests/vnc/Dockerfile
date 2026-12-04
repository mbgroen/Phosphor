# VNC servers for tests/vnc_auth_test.sh: TigerVNC's Xvnc with each RSA-AES
# security type (the ones RealVNC Server uses), on its own port:
#   5901 RA2        password only (VNC password file)
#   5902 RA2_256    user name and password (system account, via PAM)
#   5903 RA2ne      password only, session not encrypted after sign-in
#   5904 RA2ne_256  user name and password, session not encrypted after sign-in
#   5905 VncAuth    the classic VNC password, as a control
# User "tester", password "phosphor-test" (also the VNC password).
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        tigervnc-standalone-server tigervnc-tools openssl xterm x11-xserver-utils xclip \
    && rm -rf /var/lib/apt/lists/*
RUN useradd -m -s /bin/bash tester && echo 'tester:phosphor-test' | chpasswd \
    && printf 'auth include common-auth\naccount include common-account\n' > /etc/pam.d/vnc
USER tester
WORKDIR /home/tester
RUN mkdir -p .vnc && echo phosphor-test | vncpasswd -f > .vnc/passwd && chmod 600 .vnc/passwd \
    && openssl genrsa -traditional -out .vnc/rsa.pem 2048 2>/dev/null
COPY --chown=tester start.sh /home/tester/start.sh
CMD ["bash", "/home/tester/start.sh"]

#!/bin/bash
# One Xvnc per security type; see the Dockerfile.
common=(-geometry 1024x768 -depth 24 -RSAKey "$HOME/.vnc/rsa.pem" -PasswordFile "$HOME/.vnc/passwd" -localhost=0 -AlwaysShared)
Xvnc :1 -rfbport 5901 -SecurityTypes RA2 "${common[@]}" &
Xvnc :2 -rfbport 5902 -SecurityTypes RA2_256 -PlainUsers tester -RequireUsername=1 "${common[@]}" &
Xvnc :3 -rfbport 5903 -SecurityTypes RA2ne "${common[@]}" &
Xvnc :4 -rfbport 5904 -SecurityTypes RA2ne_256 -PlainUsers tester -RequireUsername=1 "${common[@]}" &
Xvnc :5 -rfbport 5905 -SecurityTypes VncAuth "${common[@]}" &
sleep 2
for d in 1 2 3 4 5; do DISPLAY=:$d xsetroot -solid "#2BD3A2"; DISPLAY=:$d xterm -geometry 80x24+40+40 & done
wait

#!/usr/bin/env python3
"""Small stand-ins for awkward VNC servers, for tests/vnc_auth_test.sh.

  fake_vnc_server.py idrac  PORT   behaves like a Dell iDRAC's VNC server:
                                   waits before listing its sign-in methods,
                                   lists "None" first, and hangs up if a
                                   client picks it. Picking "VNC password"
                                   gets a challenge (nothing after that).
  fake_vnc_server.py silent PORT   accepts connections and never says a word.

Runs until killed. Only listens on 127.0.0.1.
"""
import socket
import sys
import threading
import time


def idrac(conn):
    conn.sendall(b"RFB 003.008\n")
    conn.recv(12)
    time.sleep(2)  # the real one takes about 6 seconds
    conn.sendall(bytes([2, 1, 2]))  # two types: None, VNC password
    choice = conn.recv(1)
    if choice == bytes([2]):
        conn.sendall(bytes(16))  # challenge; the test stops before answering
        conn.recv(16)
    conn.close()  # "None" (or anything else): hang up


def silent(conn):
    try:
        while conn.recv(4096):
            pass
    except OSError:
        pass


def main():
    kind, port = sys.argv[1], int(sys.argv[2])
    handler = {"idrac": idrac, "silent": silent}[kind]
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", port))
    s.listen(8)
    while True:
        conn, _ = s.accept()
        threading.Thread(target=handler, args=(conn,), daemon=True).start()


if __name__ == "__main__":
    main()

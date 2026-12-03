# Phosphor

A free and open-source remote desktop client for **VNC, RDP and SSH**, with
one connection list for all of them. It looks and works the same on macOS,
Windows and Linux (macOS first).

- **No account, no tracking.** Connections go straight from your computer to
  your servers. Settings stay on your machine, and passwords go in the
  system keychain (macOS Keychain, Windows Credential Manager, Secret Service on Linux).
- **Self-contained builds.** The app carries every library it needs, so it
  runs on a clean machine with nothing else installed.

## Status

| Feature | State |
| --- | --- |
| Connection list, groups, favorites, search, quick-connect bar | ✅ |
| Session history (duration, outcome) | ✅ |
| Import / export `.rdp` files | ✅ |
| System / light / dark appearance | ✅ |
| **VNC**: picture quality presets, encodings, compression, scaling, view-only, clipboard, shared sessions, remote cursor | ✅ |
| VNC sign-in: VNC password, VeNCrypt (TLS + user/password), Apple Remote Desktop, UltraVNC MS-Logon | ✅ |
| VNC sign-in: RealVNC RA2 / wayvnc RSA-AES (Raspberry Pi OS defaults) | 🔜 |
| **RDP** via FreeRDP 3: NLA / TLS / RDSTLS, graphics pipeline (H.264, AVC444, RemoteFX), remote desktop follows the window size, Retina scaling, remote pointer, certificate check (trust on first use) | ✅ |
| RDP: server redirection for **GNOME remote login**, RD Gateway, sound, microphone, shared folder | ✅ wired up, needs testing against real servers |
| RDP: clipboard | 🔜 |
| **SSH** terminal (libssh + libvterm): xterm-256color, true colour, Unicode and emoji, scrollback, selection and copy/paste, mouse in vim / htop / tmux | ✅ |
| SSH sign-in: ssh-agent, default and configured keys (with passphrase), password, keyboard-interactive; `~/.ssh/config` (aliases, User, Port, IdentityFile, ProxyJump); host keys checked against `~/.ssh/known_hosts` | ✅ |
| **SFTP** file browser next to the terminal: browse, upload and download files and whole folders (drag and drop, pipelined transfers, timestamps kept), new folder, rename, delete, go to a folder in the terminal | ✅ |
| Session recording | 🔜 |
| Windows installer, Linux AppImage | later |

## Building on macOS

```bash
brew install qt cmake ninja pkg-config libvncserver qtkeychain freerdp libssh libvterm
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix qtkeychain)"
cmake --build build
open build/Phosphor.app
```

### Self-contained app and DMG

```bash
scripts/package-macos.sh
```

This writes `dist/Phosphor.app` and `dist/Phosphor-<version>-macOS-<arch>.dmg`.
The script copies Qt and all libraries into the bundle. It then fails the
build if any file still points at Homebrew.

Note: Homebrew libraries are built for the macOS version you build on, so a
DMG made on the newest macOS may not open on older versions. Release builds
should come from CI with a fixed minimum macOS version.

## Project layout

```
src/core/       connection store, history, keychain, quick-connect parser, .rdp files
src/sessions/   Session base class; VNC (libvncclient), RDP (FreeRDP) and SSH (libssh) sessions; remote screen view
src/terminal/   terminal screen (libvterm), scrollback, selection and the terminal view
src/sftp/       SFTP transfers on the SSH thread, remote folder model, transfer list
qml/            the interface (one theme file: qml/PTheme.qml)
icons/          line icons and the app icon
scripts/        packaging
tests/          end-to-end SFTP check against a real server (target phosphor-sftp-test)
```

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).
Built on [Qt](https://www.qt.io), [libvncclient](https://libvnc.github.io),
[FreeRDP](https://www.freerdp.com), [libssh](https://www.libssh.org),
[libvterm](https://www.leonerd.org.uk/code/libvterm/) and
[QtKeychain](https://github.com/frankosterfeld/qtkeychain).

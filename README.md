<p align="center">
  <img src="packaging/png/phosphor-128.png" width="96" height="96" alt="Phosphor icon">
</p>

<h1 align="center">Phosphor</h1>

<p align="center">
  A free, open-source remote desktop client for <b>VNC</b>, <b>RDP</b>, <b>SSH</b> and <b>SPICE</b>,<br>
  with one connection list for all of them, on macOS, Windows and Linux.
</p>

<p align="center">
  <a href="https://github.com/mbgroen/Phosphor/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/mbgroen/Phosphor?color=2BD3A2&label=download"></a>
  <a href="https://github.com/mbgroen/Phosphor/actions/workflows/release.yml"><img alt="Build" src="https://github.com/mbgroen/Phosphor/actions/workflows/release.yml/badge.svg"></a>
  <a href="LICENSE"><img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue"></a>
</p>

<p align="center">
  <img src="docs/screenshots/connections.png" width="820" alt="The connection list, with live previews of the last session on each card">
</p>

Phosphor keeps all your remote machines in one place: the Windows PC at the
office, the Mac in the study, the Raspberry Pi on the shelf, the server's
remote console, your virtual machines and everything you reach over SSH. Pick one and you're on it,
in a window that follows its size, with the clipboard shared and files a drag
away.

> **Work in progress.** Phosphor is young and improves with every release.
> It's developed and used daily on macOS; the Windows and Linux versions
> build and start in CI on every release but haven't been tested as
> thoroughly yet, and not every feature has been tried against every kind of
> server. Bug reports are very welcome: see [Contributing](#contributing).

- **No account, no cloud, no tracking.** Phosphor connects straight from your
  computer to your machines. Settings stay on your computer, and passwords go
  in the system keychain (macOS Keychain, Windows Credential Manager, or the
  Secret Service on Linux).
- **Nothing to install first.** Every download carries all the libraries it
  needs, so it runs on a clean machine.
- **It works out the details.** Phosphor finds the computers on your network
  that you can connect to, recognises what kind of computer each one is and
  picks the settings that suit it. Every choice can still be changed by hand.
- **Safe by default.** Server certificates, VNC server keys and SSH host keys
  are checked on every connection, and you're asked before a new or changed
  one is trusted.

## Download

Get the latest version from the [releases page](https://github.com/mbgroen/Phosphor/releases/latest).

| System | File | Requirements |
| --- | --- | --- |
| macOS | `Phosphor-<version>-macOS-arm64.dmg` | macOS 15 Sequoia or later, Apple silicon |
| Windows | `Phosphor-<version>-windows-x64-setup.exe` (installer)<br>`Phosphor-<version>-windows-x64-portable.zip` (no install) | Windows 10 (1809) or Windows 11, 64-bit |
| Linux | `Phosphor-<version>-linux-x86_64.AppImage` | x86_64 with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 36 and newer), X11 or Wayland |

`SHA256SUMS.txt` on the release page lists the checksum of every file.

**First start.** The downloads aren't signed with a paid certificate yet, so
your system asks once whether you trust them:

- **macOS**: open the DMG, drag Phosphor to Applications, then right-click it
  and choose **Open**. (Or run `xattr -dr com.apple.quarantine /Applications/Phosphor.app`.)
  Phosphor is signed with its own certificate, so once you let it use its
  saved passwords in the Keychain, updates keep that permission.
- **Windows**: if SmartScreen says it protected your PC, click **More info**,
  then **Run anyway**.
- **Linux**: make the file executable (`chmod +x Phosphor-*.AppImage`) and run
  it. Without FUSE 2 on your system, start it with `--appimage-extract-and-run`.
  To remember passwords, a Secret Service keyring must be running (GNOME
  Keyring and KWallet both provide one).

## Features

### Remote desktops: RDP

<img src="docs/screenshots/rdp-session.png" width="820" alt="An RDP session to a Linux desktop">

- Windows Remote Desktop, **GNOME Remote Desktop**, xrdp and other RDP servers,
  including GNOME's remote login, which hands you over to your own session.
- Built on FreeRDP 3: NLA, TLS and RDSTLS security; the graphics pipeline with
  H.264 (AVC420/AVC444) and RemoteFX.
- The remote desktop follows the window size, sharp on Retina and HiDPI screens.
- **Shared clipboard** for text, pictures and files, both ways: copy files in
  Finder and paste them in a folder on the remote computer, or the other way
  round. Or drag files onto the session window.
- Sound, microphone, a shared local folder and Remote Desktop Gateway.
- Opens and saves `.rdp` files.

### Remote desktops: VNC

<img src="docs/screenshots/vnc-session.png" width="820" alt="A VNC session to a Linux desktop">

- Works with any VNC server: macOS Screen Sharing, Raspberry Pi OS (wayvnc
  and RealVNC Server), RealVNC Server, TigerVNC, TightVNC, x11vnc, UltraVNC,
  the VNC server of a Dell iDRAC, and the VNC servers built into NAS boxes and
  virtual machine hosts.
- Sign-in with RSA-AES (RealVNC Server's default and wayvnc's, the whole
  session encrypted), VeNCrypt (TLS with user name and password), a VNC
  password, Apple Remote Desktop or UltraVNC MS-Logon. Phosphor picks the
  safest method the server offers; the Advanced tab lets you choose one.
  The server's key is shown with the same signature RealVNC Server displays,
  and remembered once you trust it.
- Picture quality presets, encodings and compression, scaling, view-only mode,
  shared sessions, the remote cursor drawn locally, and a shared clipboard.
- **Files** beside the screen, over SSH to the same computer (Remote Login on
  a Mac): VNC itself has no standard way to move files. Phosphor uses your
  saved SSH connection to that computer, or the VNC account.

### Virtual machines: SPICE

- The consoles of **Proxmox VE**, **libvirt / virt-manager** (QEMU/KVM) and
  **oVirt** virtual machines.
- Open the `.vv` file Proxmox gives you under Console › SPICE (double-click
  it, or use Import): Phosphor connects through Proxmox's proxy with TLS and
  checks the node's certificate, just as virt-viewer does.
- Or save a connection to a machine's SPICE port, with its password in the
  keychain.
- With the SPICE guest agent in the machine, its screen follows the window
  and the clipboard is shared. Drag files onto the window to copy them into
  the machine (its Downloads folder; the desktop on Windows).

### Terminals and files: SSH and SFTP

<img src="docs/screenshots/ssh-sftp.png" width="820" alt="An SSH terminal running htop next to the SFTP file browser">

- A full terminal: 256 colours and true colour, Unicode and emoji, 10,000
  lines of scrollback, selection, copy and paste, and the mouse in vim, htop and tmux.
- Signs in with your SSH agent, your keys (with passphrase), a password or
  keyboard-interactive. Pick a key from the ones in `~/.ssh` instead of
  typing its path; Phosphor only offers private keys. Reads `~/.ssh/config` (host aliases, `User`, `Port`,
  `IdentityFile`, `ProxyJump`) and checks host keys against `~/.ssh/known_hosts`,
  just like the `ssh` command.
- **SFTP file browser** next to the terminal: browse, upload and download files
  and whole folders (with drag and drop), create, rename and delete, and jump
  the terminal to the folder you're looking at.

### One place for everything

<img src="docs/screenshots/editor.png" width="820" alt="The connection editor">

- **Nearby**: the Macs, Raspberry Pis, PCs and servers on your network that
  announce screen sharing, Remote Desktop or SSH (over Bonjour/mDNS) are
  listed, ready to connect with one click. Built in, so it works the same on
  macOS, Windows and Linux.
- **Knows the system.** Choose (or let Phosphor recognise) macOS, Windows,
  Linux, Raspberry Pi OS or a Dell iDRAC, and the settings and tips that suit
  it are filled in, such as the iDRAC's VNC port and sign-in. Anything else
  works too: leave it on "Not specified" and set what you need.
- Connections in groups, with favourites, search and live previews of your
  last session.
- A quick-connect bar: type `workstation.local`, `nas:5901`, `rdp desktop`,
  `ssh me@server` or `spice://vmhost:5900` and press Return.
- Several sessions open at once in the sidebar, and a session log with
  duration and outcome.
- **Zoom** any graphical session (fit, or 50% to 300%), remembered for each
  connection.
- Light and dark appearance, following your system, in phosphor green or amber.

<img src="docs/screenshots/certificate.png" width="820" alt="Asked before trusting a VNC server's key on the first connection">

## Status and roadmap

| Area | State |
| --- | --- |
| Connection list, groups, favourites, search, quick connect, session log | ✅ |
| RDP: security, graphics pipeline, window-sized desktop, certificates, clipboard (text and pictures) | ✅ |
| RDP: files through the clipboard and by dragging, both ways | ✅ new, needs testing against Windows |
| VNC: Files panel over SSH | ✅ new |
| SPICE: drag files into the machine (with the guest agent) | ✅ new, needs testing |
| RDP: GNOME remote login, RD Gateway, sound, microphone, shared folder | ✅ built, needs testing against more servers |
| VNC: quality, encodings, scaling, view-only, clipboard, sign-in methods above | ✅ |
| VNC: RSA-AES sign-in (RealVNC Server, wayvnc, TigerVNC) and server-key trust | ✅ |
| VNC: choice of sign-in method, Dell iDRAC | ✅ new, needs testing against more servers |
| Nearby computers (Bonjour/mDNS), system presets and detection | ✅ new |
| SPICE: display, keyboard and mouse, password, TLS, `.vv` files (Proxmox) | ✅ new |
| SPICE: screen follows the window, clipboard (with the guest agent) | ✅ new, needs testing against more machines |
| Zoom for every graphical session, amber or green accent | ✅ new |
| VNC over TLS ("SSL Encryption" on a Dell iDRAC, x11vnc `-ssl`) | 🔜 |
| Windows and Linux versions: tested as thoroughly as macOS | 🔜 in progress |
| SSH terminal, sign-in, `~/.ssh/config`, host keys | ✅ |
| SFTP file browser | ✅ |
| Session recording | 🔜 |
| Builds for macOS, Windows (installer) and Linux (AppImage) | ✅ |
| Signed and notarized downloads | 🔜 |

What comes next, and in which version, is in the [roadmap](ROADMAP.md).

## Building from source

Phosphor is C++17 and Qt 6 (Qt Quick), built with CMake. It needs Qt 6.5 or
later, FreeRDP 3, LibVNCServer (its client library), libssh 0.11 or later,
libvterm 0.3, QtKeychain and spice-client-glib (the GTK-free half of
spice-gtk, which `scripts/build-spice.sh` builds).

### macOS

```bash
brew install qt cmake ninja pkg-config libvncserver qtkeychain freerdp libssh libvterm \
    glib json-glib gstreamer pixman jpeg-turbo opus lz4 spice-protocol openssl@4
PKG_CONFIG_PATH="$(brew --prefix openssl@4)/lib/pkgconfig" scripts/build-spice.sh "$PWD/build-deps/spice"
export PKG_CONFIG_PATH="$PWD/build-deps/spice/lib/pkgconfig:$(brew --prefix openssl@4)/lib/pkgconfig"
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix qtkeychain)"
cmake --build build
open build/Phosphor.app
```

`scripts/package-macos.sh` makes the self-contained `dist/Phosphor.app` and a
DMG. It copies Qt and every library into the bundle, fails if anything still
points at Homebrew, and sets the minimum macOS version from the bundled
libraries (Homebrew builds them for the macOS they're installed on).

### Linux

Most distributions don't ship all dependencies in new enough versions yet, so
`scripts/build-linux-deps.sh` builds them (on Ubuntu 22.04, or a container of
it). It takes Qt from qt.io and compiles FreeRDP, libssh, libvterm,
LibVNCServer, QtKeychain and spice-client-glib from pinned releases:

```bash
scripts/build-linux-deps.sh /opt/phosphor-deps    # once; uses sudo for apt
scripts/package-linux.sh /opt/phosphor-deps       # -> dist/Phosphor-<version>-linux-x86_64.AppImage
```

On a distribution with recent packages (Arch, Fedora 42 and newer, Debian 13)
you can build against the system libraries instead with the plain CMake
commands from the macOS section.

### Windows

Use the **UCRT64** shell of [MSYS2](https://www.msys2.org):

```bash
pacman -S --needed zip mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-svg,qt6-tools,freerdp,libvncserver,libssh,libvterm,qtkeychain,spice-gtk,nsis}
scripts/package-windows.sh    # -> dist/Phosphor-<version>-windows-x64-setup.exe and -portable.zip
```

The script copies Qt (with `windeployqt6`) and every DLL from MSYS2 next to
`Phosphor.exe`, checks that nothing is left behind, and builds the installer
with NSIS.

### Releases

[`.github/workflows/release.yml`](.github/workflows/release.yml) builds all
three when a GitHub release is published, and attaches the files and their
checksums to it. The release tag must match the version in `CMakeLists.txt`
(tag `v0.2.0` for `project(Phosphor VERSION 0.2.0)`). **Run workflow** on the
Actions tab builds them without making a release.

### Tests

The end-to-end tests run the app's own session code against real servers:

```bash
# SFTP: upload and download round trip
cmake --build build --target phosphor-sftp-test

# RDP clipboard: text, pictures and files both ways, against xrdp in Docker
# (--privileged lets xrdp show pasted files through FUSE)
docker build -t phosphor-xrdp-test tests/xrdp
docker run -d --rm --name phosphor-xrdp --privileged -p 127.0.0.1:3391:3389 phosphor-xrdp-test
cmake --build build --target phosphor-rdp-clipboard-test
tests/rdp_clipboard_test.sh

# VNC sign-in: every RSA-AES type against TigerVNC and wayvnc in Docker,
# plus the AES-EAX test vectors and the encrypted relay
docker build -t phosphor-vnc-test tests/vnc
docker build -t phosphor-wayvnc-test tests/wayvnc
docker run -d --rm --name phosphor-vnc -p 127.0.0.1:5901-5905:5901-5905 phosphor-vnc-test
docker run -d --rm --name phosphor-wayvnc -p 127.0.0.1:5910:5900 phosphor-wayvnc-test
cmake --build build --target phosphor-vnc-auth-test phosphor-eax-test
tests/vnc_auth_test.sh

# SPICE: QEMU machines in Docker, with a password, and the way Proxmox does
# it (a .vv file, TLS with its own certificate authority, through a proxy)
tests/spice_test.sh

# Nearby: the mDNS message code, then a 5-second look at your network
cmake --build build --target phosphor-nearby-test
build/phosphor-nearby-test

# OpenSSL still works after a VNC password check; the SSH key finder;
# password storage (under a test name in the keychain)
cmake --build build --target phosphor-openssl-test phosphor-sshkeys-test phosphor-credentials-test
build/phosphor-openssl-test && build/phosphor-sshkeys-test && build/phosphor-credentials-test
```

Signing the macOS app so the Keychain keeps trusting it across updates is
described in [packaging/macos/SIGNING.md](packaging/macos/SIGNING.md).

## Project layout

```
src/core/       connection store, history, keychain, quick-connect parser, .rdp files
src/sessions/   Session base class; VNC (libvncclient), RDP (FreeRDP) and SSH (libssh) sessions; remote screen view
src/terminal/   terminal screen (libvterm), scrollback, selection and the terminal view
src/sftp/       SFTP transfers on the SSH thread, remote folder model, transfer list
qml/            the interface (one theme file: qml/PTheme.qml)
icons/          line icons and the app icon (icons/app.svg)
packaging/      macOS bundle files, Windows icon and installer, Linux desktop entry
scripts/        dependency builds and packaging for each system; scripts/make-icons.sh
tests/          end-to-end tests against real servers
tools/          small helpers that render the icons and installer pictures
docs/           screenshots
```

## Contributing

Bug reports and pull requests are welcome. For a bug, say which system and
which kind of server you connect to (for example "Windows 11 RDP", "RealVNC
Server 7", "OpenSSH 9.6"), and what you expected to happen. For larger
changes, open an issue first so we can agree on the approach.

## License

Phosphor is free software under the [GNU General Public License v3.0 or later](LICENSE).

It's built on [Qt](https://www.qt.io), [FreeRDP](https://www.freerdp.com),
[LibVNCServer](https://libvnc.github.io), [libssh](https://www.libssh.org),
[libvterm](https://www.leonerd.org.uk/code/libvterm/) and
[QtKeychain](https://github.com/frankosterfeld/qtkeychain). Thank you to
everyone who works on them.

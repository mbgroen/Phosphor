<p align="center">
  <img src="packaging/png/phosphor-128.png" width="96" height="96" alt="Phosphor icon">
</p>

<h1 align="center">Phosphor</h1>

<p align="center">
  A free, open-source remote desktop client for <b>VNC</b>, <b>RDP</b>, <b>SPICE</b>, <b>SSH</b> and <b>serial</b>,<br>
  with one connection list for all of them, on macOS, Windows and Linux.
</p>

<p align="center">
  <a href="https://github.com/mbgroen/Phosphor/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/mbgroen/Phosphor?color=2BD3A2&label=download"></a>
  <a href="https://github.com/mbgroen/Phosphor/actions/workflows/release.yml"><img alt="Build" src="https://github.com/mbgroen/Phosphor/actions/workflows/release.yml/badge.svg"></a>
  <a href="LICENSE"><img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue"></a>
</p>

<p align="center">
  <img src="docs/screenshots/connections.png" width="820" alt="The connection list: VNC, RDP, SSH, SPICE and serial connections in groups, with live previews of recent sessions">
</p>

Phosphor keeps all your remote machines in one place: the Windows PC at the
office, the Mac in the study, the Raspberry Pi on the shelf, the server's
remote console, your virtual machines, everything you reach over SSH and the
router on the end of a console cable. Pick one and you're on it, in a window
that follows its size, with the clipboard shared and files a drag away.

- **No account, no cloud, no tracking.** Phosphor connects straight from your
  computer to your machines. Settings stay on your computer, and passwords go
  in the system keychain (macOS Keychain, Windows Credential Manager, or the
  Secret Service on Linux). The only other request it makes is a daily look
  at GitHub for a new version, which sends nothing about you (turn it off in
  Settings; the `.deb` packages don't do it at all).
- **Nothing to install first.** Every download carries all the libraries it
  needs, so it runs on a clean machine. (The `.deb` packages instead use
  Debian's own libraries, which apt installs with them.)
- **It works out the details.** Phosphor finds the computers on your network
  that you can connect to, recognises what kind of computer each one is and
  picks the settings that suit it. Every choice can still be changed by hand,
  and the advanced ones stay out of the way until you need them.
- **Safe by default.** Server certificates, VNC server keys and SSH host keys
  are checked on every connection, and you're asked before a new or changed
  one is trusted.

> Phosphor is young and improves with every release. It's used daily on
> macOS and tested on Windows and Linux before each release, but not every
> feature has been tried against every kind of server. Bug reports are very
> welcome: see [Contributing](#contributing).

**Contents:** [Download](#download) · [Requirements](#requirements) ·
[Features](#features) · [What works with what](#what-works-with-what) ·
[Setting up the other computer](#setting-up-the-other-computer) ·
[Keyboard shortcuts](#keyboard-shortcuts) · [Status](#status-and-roadmap) ·
[Building from source](#building-from-source) · [Contributing](#contributing)

## Download

Get the latest version from the [releases page](https://github.com/mbgroen/Phosphor/releases/latest).

| System | File |
| --- | --- |
| macOS | `Phosphor-<version>-macOS-arm64.dmg` |
| Windows | `Phosphor-<version>-windows-x64-setup.exe` (installer)<br>`Phosphor-<version>-windows-x64-portable.zip` (no install, runs from a folder or USB stick) |
| Linux | `Phosphor-<version>-linux-x86_64.AppImage` |
| Raspberry Pi OS (64-bit) and Debian 13 | `phosphor_<version>_arm64.deb` |
| Debian 13 on a PC | `phosphor_<version>_amd64.deb` |

`SHA256SUMS.txt` on the release page lists the checksum of every file.

**First start.** The downloads aren't signed with a paid certificate yet, so
your system asks once whether you trust them:

- **macOS**: open the DMG, drag Phosphor to Applications, then right-click it
  and choose **Open**. (Or run `xattr -dr com.apple.quarantine /Applications/Phosphor.app`.)
  Phosphor is signed with its own certificate, so once you let it use its
  saved passwords in the Keychain, updates keep that permission.
- **Windows**: if SmartScreen says it protected your PC, click **More info**,
  then **Run anyway**.
- **Debian 13 "trixie" and Raspberry Pi OS based on it**: install the package
  with `sudo apt install ./phosphor_<version>_<arch>.deb` (apt fetches the
  libraries it needs). It's also meant for the Markt app of
  [Lychee Desktop](https://github.com/mbgroen/LycheeDesktop). This package has
  no update check of its own: updates come through apt.
- **Linux (AppImage)**: make the file executable (`chmod +x Phosphor-*.AppImage`) and run
  it. Without FUSE 2 on your system, start it with `--appimage-extract-and-run`.

## Requirements

| | Minimum |
| --- | --- |
| **macOS** | macOS 15 Sequoia or later, Apple silicon (M1 or newer) |
| **Windows** | Windows 10 version 1809 or Windows 11, 64-bit (x64) |
| **Linux** | AppImage: x86_64 with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 36 and newer), X11 or Wayland.<br>`.deb`: Debian 13 or Raspberry Pi OS based on it, 64-bit (arm64 or amd64), X11 or Wayland |
| **Passwords** | Keychain on macOS and Credential Manager on Windows are built in. On Linux, a Secret Service keyring (GNOME Keyring or KWallet) must run to remember passwords. |
| **Nearby** | Computers that announce themselves over Bonjour/mDNS on the same network. Works the same on all three systems; nothing extra to install. |
| **Serial** | A USB serial adapter or console cable. On Linux your account must be in the `dialout` group (Phosphor tells you how if it isn't). |

## Features

### Remote desktops: RDP

<img src="docs/screenshots/rdp-session.png" width="820" alt="An RDP session to a Linux desktop through a jump host, zoomed to 200%, with its files beside it">

- Windows Remote Desktop, **GNOME Remote Desktop**, xrdp and other RDP servers,
  including GNOME's remote login, which hands you over to your own session.
- Built on FreeRDP 3: NLA, TLS and RDSTLS security; the graphics pipeline with
  H.264 (AVC420/AVC444) and RemoteFX.
- The remote desktop follows the window size, sharp on Retina and HiDPI screens.
- **Shared clipboard** for text, pictures and files, both ways: copy files in
  Finder or Explorer and paste them in a folder on the remote computer, or
  the other way round. Or drag files onto the session window.
- Sound, microphone, a shared local folder, this computer's printers and
  Remote Desktop Gateway.
- **Files** beside the screen too, over SSH to the same computer, as for VNC.
  Without SSH (usual on Windows) the panel tells you to drag or paste files
  instead.
- **Up to four monitors**, shown one at a time: switch in the toolbar.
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
- **The remote screen can follow the window** (Display › Scaling › Resize the
  remote screen to the window) on servers that allow it, such as TigerVNC
  and wayvnc (Raspberry Pi OS). Other servers are scaled to fit.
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
- Its sound plays here, and your microphone can be passed on. Up to four
  monitors, shown one at a time (switch in the toolbar), and a shared folder
  the machine opens as a drive (with spice-webdavd in it). With SSH in the
  machine, the **Files** panel works beside it as well.
- A self-signed TLS certificate (libvirt, oVirt) is shown for you to check
  the first time, then remembered.

### Terminals and files: SSH and SFTP

<img src="docs/screenshots/ssh-sftp.png" width="820" alt="An SSH terminal running htop next to the SFTP file browser">

- A full terminal: 256 colours and true colour, Unicode and emoji, 10,000
  lines of scrollback, selection, copy and paste, a right-click menu, and the
  mouse in vim, htop and tmux.
- Signs in with your SSH agent, your keys (with passphrase), a password or
  keyboard-interactive. Pick a key from the ones in `~/.ssh` instead of
  typing its path; Phosphor only offers private keys. Reads `~/.ssh/config`
  (host aliases, `User`, `Port`, `IdentityFile`, `ProxyJump`) and checks host
  keys against `~/.ssh/known_hosts`, just like the `ssh` command.
- **SFTP file browser** next to the terminal: browse, upload and download files
  and whole folders (with drag and drop), create, rename and delete, and jump
  the terminal to the folder you're looking at.

### Serial consoles

- Routers and switches, a Raspberry Pi on a USB serial cable, a server's
  serial port: the same terminal as SSH, over a cable.
- Pick the adapter from a list of the ones that are plugged in. Phosphor
  remembers the adapter itself, so it finds it again after you move it to
  another USB socket.
- 115200 8N1 by default, as almost all equipment uses; speed is on the first
  tab, and data bits, parity, stop bits and flow control are under Advanced.
- Press Return on connecting so the prompt appears, and **Send Break** in the
  terminal menu (for a router's boot menu or a Linux SysRq).
- Type `serial` in quick connect to open the first USB adapter at once, or
  `serial COM3 9600` for a particular port and speed.

### Connect through a jump host

<img src="docs/screenshots/editor.png" width="820" alt="Connect through: an RDP connection that goes through a saved SSH connection">

- Reach a computer that only another computer can see, such as a machine on
  a lab or office network behind a bastion host. Any connection (VNC, RDP,
  SPICE or SSH) can go through one of your saved SSH connections: choose it
  under **Connect through** on the editor's Advanced tab.
- The computer's name is looked up on the far side, and its certificate,
  server key or host key is still checked under its own name.
- The jump host's password and host key are asked in the same sign-in card as
  everything else.

<img src="docs/screenshots/host-key.png" width="820" alt="Asked before trusting a server's host key on the first connection, through a jump host">

### Take your connections to another computer

- **Export** with the button next to Import at the top of the home screen,
  or a single connection from its card menu. Tick the groups and connections that go in the file; the jump
  hosts they go through come along by themselves. The file ends in `.phr`.
- **Saved passwords stay out**, unless you include them under Advanced. They
  are then encrypted (AES-256-GCM, with the key made from your password by
  Argon2id) with a password you choose, and whoever imports the file needs
  it. It has to be at least 12 characters; a hint shows how strong it is,
  and Phosphor can suggest a strong one. Things that only make sense on your
  computer, such as a shared folder or when you last connected, are left out.
- **Import** by opening the file (double-click it, drop it on the list, or
  use the Import button at the top of the home screen). You see what's in it first: new
  connections are ticked, and for one that's already here you choose to
  replace it or keep both. Groups are merged and jump-host links still point
  at the right computer.
- **Or keep them in sync**: in Settings, choose a folder your computers
  share (iCloud Drive, Dropbox, OneDrive, a network share) and Phosphor keeps
  the same connections on all of them. Passwords stay on each computer.

<img src="docs/screenshots/settings-sync.png" width="820" alt="Settings: connections kept in sync through a Dropbox folder, and checking for updates">

### Side by side

<img src="docs/screenshots/side-by-side.png" width="820" alt="Two sessions in one window: an SSH terminal on the left and an RDP desktop on the right">

- Show two live sessions next to each other, of any kind: **Side by Side
  With** in a session's **…** menu lists the others that are open. While
  they're side by side, the ⧉ button in the toolbar shows one on its own
  again.
- The one you're working in is bright, the other dimmed; click it to switch.
  Drag the line between them to share the space differently.
- Remote screens that follow the window follow their half of it.

### One place for everything

- **Nearby**: the Macs, Raspberry Pis, PCs and servers on your network that
  announce screen sharing, Remote Desktop or SSH (over Bonjour/mDNS) are
  listed, ready to connect with one click.
- **Knows the system.** Choose (or let Phosphor recognise) macOS, Windows,
  Linux, Raspberry Pi OS or a Dell iDRAC, and the settings and tips that suit
  it are filled in, such as the iDRAC's VNC port and sign-in. Anything else
  works too: leave it on "Not specified" and set what you need.
- **Start from what you have**: a new connection begins from a preset (any
  VNC server, Windows or GNOME over RDP, an SSH server, a virtual machine, a
  console cable) with the right kind and defaults already chosen.
- Connections in groups, with favourites (click the star on a card), search,
  and a card or list view. Cards show a live preview of the session, and
  whether the computer is online.
- **Groups you arrange by hand**: drag a connection onto a group in the
  sidebar, or use **Move to Group** in its menu. The **+** next to GROUPS
  makes a new one. Double-click a group (or right-click it) to rename it, and
  every connection in it follows. Deleting a group keeps its connections.
- **Only what's online**: the **Online** chip next to the protocol filters
  shows just the computers that answer right now, in every group and
  together with search. Phosphor remembers whether it's on.
- **Quick connect**: type `workstation.local`, `nas:5901`, `rdp desktop`,
  `ssh me@server`, `spice://vmhost:5900` or `serial` in the search field and
  press Return.
- Several sessions open at once in the sidebar. **Recently used**, and a
  session log with duration and outcome.
- **Sidebar sections that fold up**: click LIBRARY, GROUPS or LIVE to fold
  it, and again to open it, so a long list of groups or sessions still fits.
  A folded section shows how many it holds, and Phosphor remembers which are
  folded. Dragging a connection onto folded GROUPS opens it.
- **Zoom** any graphical session (fit, or 50% to 300%), remembered for each
  connection. It enlarges the picture, so it works with every server. For
  RDP to Windows you can let Windows draw larger instead, which stays sharp
  (editor › Display › Zoom). ⌥⌘0 switches between Fit and 100% around the
  pointer, or 200% when Fit is already about 100%. Zoomed
  in, rest the pointer near an edge of the window to slide the view, or drag
  in the small overview map in the corner. Both can be switched off in the
  zoom menu.
- **Record a session** from the toolbar's … menu: VNC, RDP and SPICE to a video
  file, SSH and serial to an [asciinema](https://asciinema.org) recording.
  Saved in your Movies (Videos) folder, under Phosphor. Terminal recordings
  play in Phosphor itself: a timeline, speed, long pauses skipped, and text
  you can copy.
- **Updates itself.** A new version is downloaded in the background, checked
  against its signature, and installed when you quit.
- **Themes.** Phosphor (the default), Amber and Blue, each in light
  and dark. Pick one in Settings › Appearance; light and dark follow your
  system, or choose one there too.

<img src="docs/screenshots/player.png" width="820" alt="A terminal recording playing in Phosphor: htop on a server, with the timeline, speed and Skip pauses below it">

## What works with what

| | VNC | RDP | SPICE | SSH | Serial |
| --- | :-: | :-: | :-: | :-: | :-: |
| Remote screen follows the window | ✅ ¹ | ✅ | ✅ ² | ✅ | – |
| Zoom (fit, 50–300%) | ✅ | ✅ | ✅ | text size | text size |
| Shared clipboard: text | ✅ | ✅ | ✅ ² | ✅ | ✅ |
| Shared clipboard: pictures and files | – | ✅ | – | – | – |
| Copy files to the remote computer | ✅ ³ | ✅ | ✅ ² | ✅ | – |
| Copy files from the remote computer | ✅ ³ | ✅ | ✅ ³ | ✅ | – |
| Files panel (SFTP over SSH) | ✅ ³ | ✅ ³ | ✅ ³ | ✅ | – |
| Sound and microphone | – | ✅ | ✅ | – | – |
| Encryption | RSA-AES, TLS | TLS, NLA | TLS | ✅ | local cable |
| Checks the server's identity | server key | certificate | certificate | host key | – |
| Password saved in the keychain | ✅ | ✅ | ✅ | ✅ (and key passphrases) | – |
| Connect through a jump host | ✅ | ✅ | ✅ | ✅ | – |
| Found by Nearby | ✅ | ✅ | – | ✅ | – |

¹ On VNC servers that allow it (TigerVNC, wayvnc); others are zoomed to
fit. ² With the SPICE guest agent in the virtual machine. ³ Through
the Files panel, over SSH to the same computer.

## Setting up the other computer

Most computers need remote access switched on once.

- **Mac**: System Settings › General › Sharing. **Screen Sharing** for VNC,
  **Remote Login** for SSH (and for the Files panel next to a remote screen).
- **Windows**: Settings › System › Remote Desktop (Windows Pro, Enterprise
  or Education; the Home editions can't be connected to over RDP). For the
  Files panel: Settings › System › Optional features › OpenSSH Server.
- **Linux with GNOME**: Settings › System › Remote Desktop. *Desktop Sharing*
  shares the screen of someone who's signed in; *Remote Login* gives you your
  own session at the sign-in screen. Other desktops: xrdp, or a VNC server
  such as TigerVNC or x11vnc.
- **Raspberry Pi OS**: `sudo raspi-config` › Interface Options › VNC (and SSH).
- **Proxmox VE**: set the virtual machine's Display to SPICE, then use
  Console › SPICE and open the downloaded `.vv` file in Phosphor. Install the
  SPICE guest tools in the machine for clipboard, resizing and files.
- **Dell iDRAC**: switch on the VNC server in the iDRAC's web interface (under
  Services), and choose "Dell iDRAC" as the system in Phosphor.
- **Serial**: most USB serial adapters (FTDI, Silicon Labs CP210x, WCH CH34x,
  Prolific) work with the drivers built into macOS and Linux; Windows usually
  installs the driver through Windows Update.

## Keyboard shortcuts

| | macOS | Windows and Linux |
| --- | --- | --- |
| New connection | ⌘N | Ctrl+N |
| Find a connection, or quick connect | ⌘F or ⌘K | Ctrl+F or Ctrl+K |
| Session log | ⇧⌘H | Ctrl+Shift+H |
| All shortcuts | ⌘/ | Ctrl+Shift+/ |
| Move between connections, connect | arrow keys, Return | arrow keys, Return |
| Star or unstar the selected connection | Space | Space |
| Fold a sidebar section up or open it (LIBRARY, GROUPS, LIVE selected) | Return or Space, ← → | Return or Space, ← → |
| The selected connection's menu (edit, move, delete) | ⌘⌫ or the Menu key | Shift+F10 or the Menu key |
| Settings | ⌘, | Ctrl+, |
| Zoom in, out (graphical sessions) | ⌥⌘+ ⌥⌘−, or pinch | Ctrl+Alt++ Ctrl+Alt+− |
| Switch between Fit and zoomed in | ⌥⌘0, or a two-finger double tap | Ctrl+Alt+0 |
| Move around while zoomed in | ⌥⌘ + arrow keys | Ctrl+Alt + arrow keys |
| Copy and paste (terminal) | ⌘C ⌘V | Ctrl+Shift+C Ctrl+Shift+V |
| Text size (terminal) | ⌘+ ⌘− | Ctrl+Shift++ Ctrl+Shift+− |
| Recordings: play or pause, 5 seconds back or forward, slower or faster | Space, ← →, [ ] | Space, ← →, [ ] |

## Status and roadmap

| Area | State |
| --- | --- |
| Connection list, groups, favourites, search, quick connect, session log | ✅ |
| Nearby computers (Bonjour/mDNS), system presets and detection | ✅ |
| RDP: security, graphics pipeline, window-sized desktop, certificates, clipboard | ✅ |
| RDP: files through the clipboard and by dragging, both ways | ✅ |
| RDP: GNOME remote login, RD Gateway, sound, microphone, shared folder | ✅ built, needs testing against more servers |
| RDP: several monitors, printers | ✅ new in 0.2.0, needs testing against Windows |
| VNC: quality, encodings, scaling, view-only, clipboard, all sign-in methods above | ✅ |
| VNC: Files panel over SSH | ✅ |
| VNC: Dell iDRAC, choice of sign-in method | ✅ needs testing against more servers |
| SPICE: display, keyboard and mouse, password, TLS, `.vv` files (Proxmox) | ✅ |
| SPICE: screen follows the window, clipboard, dragging files in | ✅ needs testing against more machines |
| SPICE: sound, microphone, several monitors, shared folder, self-signed certificates | ✅ new in 0.2.0, needs testing against more machines |
| SSH terminal, sign-in, `~/.ssh/config`, host keys, SFTP file browser | ✅ |
| Zoom for every graphical session | ✅ |
| Connect through a jump host | ✅ new in 0.1.6 |
| Serial consoles | ✅ new in 0.1.6 |
| Export and import connections (`.phr` files) | ✅ new in 0.1.7 |
| Export files: passwords protected with Argon2id, strength hint, suggested password | ✅ new in 0.1.8 |
| Connections kept in sync through a shared folder | ✅ new in 0.2.0, needs testing with more cloud folders |
| Side by side: two sessions next to each other | ✅ new in 0.2.0 |
| Session recording: video, and asciinema for terminals | ✅ new in 0.2.0 (video on macOS since 0.2.1) |
| Playing terminal recordings (`.cast`, also from asciinema) | ✅ new in 0.3.0 |
| Updates from within Phosphor, signed and checked | ✅ new in 0.3.0 (the Mac app, the Windows installer, the AppImage) |
| Online filter on the home screen | ✅ new in 0.4.0 |
| Groups you arrange by hand (drag, rename, delete) | ✅ new in 0.5.0 |
| Moving around a zoomed-in screen: edge panning, overview map, Fit ⇄ zoomed in | ✅ new in 1.0.0 |
| Files panel beside RDP and SPICE sessions | ✅ new in 1.0.0 |
| Same fonts on every system (Inter, JetBrains Mono), keyboard and screen-reader support | ✅ new in 1.0.0 |
| Sidebar sections that fold up (Library, Groups, Live) | ✅ new in 1.1.0 |
| Builds for macOS, Windows (installer and portable) and Linux (AppImage) | ✅ |
| VNC over TLS from the first byte ("SSL Encryption" on a Dell iDRAC, x11vnc `-ssl`) | 🔜 |
| Wake-on-LAN, import from other clients, Telnet, Mosh | 🔜 |
| Signed and notarized downloads | 🔜 |

What comes next, and in which version, is in the [roadmap](ROADMAP.md).

## Building from source

Phosphor is C++17 and Qt 6 (Qt Quick), built with CMake. It needs Qt 6.8 or
later (with Qt SerialPort and Qt Multimedia), FreeRDP 3, LibVNCServer (its client library), libssh 0.11 or later,
libvterm 0.3, QtKeychain and spice-client-glib (the GTK-free half of
spice-gtk, which `scripts/build-spice.sh` builds).

### macOS

```bash
brew install qt cmake ninja pkg-config libvncserver qtkeychain freerdp libssh libvterm \
    glib json-glib gstreamer pixman jpeg-turbo opus lz4 spice-protocol openssl@4 libsodium \
    libsoup libxml2 gettext
PKG_CONFIG_PATH="$(brew --prefix openssl@4)/lib/pkgconfig:$(brew --prefix libxml2)/lib/pkgconfig" \
    scripts/build-spice.sh "$PWD/build-deps/spice"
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

On a distribution with recent packages (Arch, Fedora 42 and newer) you can
build against the system libraries instead with the plain CMake commands from
the macOS section. On Debian 13 add `-DPHOSPHOR_DISTRO_PACKAGE=ON`.

The `.deb` packages are built against Debian 13's own libraries, on Debian 13
(or in a `debian:trixie` container):

```bash
scripts/package-deb.sh --install-deps             # -> dist/phosphor_<version>_<arch>.deb
scripts/check-deb.sh dist/phosphor_*.deb          # in a fresh debian:trixie container
```

### Windows

Use the **UCRT64** shell of [MSYS2](https://www.msys2.org):

```bash
pacman -S --needed zip mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-svg,qt6-serialport,qt6-multimedia,qt6-tools,freerdp,libvncserver,libssh,libvterm,libsodium,qtkeychain,spice-gtk,nsis}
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
# resizing the remote desktop to the window,
# plus the AES-EAX test vectors and the encrypted relay
docker build -t phosphor-vnc-test tests/vnc
docker build -t phosphor-wayvnc-test tests/wayvnc
docker run -d --rm --name phosphor-vnc -p 127.0.0.1:5901-5905:5901-5905 phosphor-vnc-test
docker run -d --rm --name phosphor-wayvnc -p 127.0.0.1:5910:5900 phosphor-wayvnc-test
cmake --build build --target phosphor-vnc-auth-test phosphor-eax-test
tests/vnc_auth_test.sh

# Losing the VNC server and reconnecting, against wayvnc in Docker (starts its
# own containers from the image above)
cmake --build build --target phosphor-vnc-reconnect-test
tests/vnc_reconnect_test.sh

# SPICE: QEMU machines in Docker, with a password, and the way Proxmox does
# it (a .vv file, TLS with its own certificate authority, through a proxy)
tests/spice_test.sh

# Connect through a jump host: SSH to a computer only the jump host can reach
# (tests/jump_test.cpp shows the two Docker containers it needs)
cmake --build build --target phosphor-jump-test

# Session recording: a video and an asciinema file from stand-in sessions
cmake --build build --target phosphor-recording-test && build/phosphor-recording-test

# Playing terminal recordings (asciicast 2 and 3, jumping, pauses, speed)
cmake --build build --target phosphor-cast-player-test && build/phosphor-cast-player-test

# Updates against a stand-in for GitHub: versions, signatures, checksums, download
cmake --build build --target phosphor-updater-test && build/phosphor-updater-test

# Serial console against a pseudo-terminal, no hardware needed (macOS, Linux)
cmake --build build --target phosphor-serial-test
build/phosphor-serial-test

# Nearby: the mDNS message code, then a 5-second look at your network
cmake --build build --target phosphor-nearby-test
build/phosphor-nearby-test

# OpenSSL still works after a VNC password check; the SSH key finder;
# password storage (under a test name in the keychain)
cmake --build build --target phosphor-openssl-test phosphor-sshkeys-test phosphor-credentials-test
build/phosphor-openssl-test && build/phosphor-sshkeys-test && build/phosphor-credentials-test

# Keeping connections in sync through a folder (uses its own test store):
cmake --build build --target phosphor-sync-test && build/phosphor-sync-test

# Export and import: what goes in a .phr file, the password encryption,
# and importing into a test store (your own list is never touched)
cmake --build build --target phosphor-transfer-test
build/phosphor-transfer-test
```

Signing the macOS app so the Keychain keeps trusting it across updates is
described in [packaging/macos/SIGNING.md](packaging/macos/SIGNING.md).

## Project layout

```
src/core/       connection store, history, keychain, quick-connect parser, .rdp and .vv files,
                Nearby (mDNS), reachability, serial port list, sync, export and import, updates
src/sessions/   Session base class; VNC (libvncclient), RDP (FreeRDP), SPICE (spice-client-glib),
                SSH (libssh) and serial (Qt SerialPort) sessions; jump-host tunnels; remote screen view;
                session recording
src/terminal/   terminal screen (libvterm), scrollback, selection and the terminal view
src/sftp/       SFTP transfers on the SSH thread, remote folder model, transfer list
qml/            the interface (one theme file: qml/PTheme.qml)
icons/          line icons and the app icon (icons/app.svg)
fonts/          Inter and JetBrains Mono (SIL Open Font License 1.1)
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

## Support Phosphor

Phosphor is free and stays free. If it saves you time and you'd like to give
something back, you can [sponsor it on GitHub](https://github.com/sponsors/mbgroen).
Bug reports, ideas and pull requests help just as much.

## License

Phosphor is free software under the [GNU General Public License v3.0 or later](LICENSE).

It's built on [Qt](https://www.qt.io), [FreeRDP](https://www.freerdp.com),
[LibVNCServer](https://libvnc.github.io), [libssh](https://www.libssh.org),
[libvterm](https://www.leonerd.org.uk/code/libvterm/),
[spice-gtk](https://gitlab.freedesktop.org/spice/spice-gtk) and
[QtKeychain](https://github.com/frankosterfeld/qtkeychain), and it brings
the [Inter](https://rsms.me/inter/) and
[JetBrains Mono](https://www.jetbrains.com/lp/mono/) fonts (SIL Open Font
License 1.1, in [fonts/](fonts)). Thank you to everyone who works on them.

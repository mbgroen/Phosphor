# Roadmap

What's planned for Phosphor, roughly in order. Plans change; the
[issues](https://github.com/mbgroen/Phosphor/issues) are the place to ask for
something or to say what matters most to you.

Version numbers: the first is the major version, the second goes up when
features are added (0.2.0), and the third for fixes only (0.2.1).

## 0.1.4 (released)

- **SPICE.** Open the consoles of Proxmox, libvirt/virt-manager and oVirt
  virtual machines, including the `.vv` files Proxmox hands out (TLS, its
  certificate and proxy). Screen follows the window and the clipboard is
  shared when the guest agent runs.
- **Zoom, for every graphical session (VNC, RDP and SPICE).** Fit, 50% to
  300%, ⌥⌘+ and ⌥⌘− (Ctrl+Alt on Windows and Linux), pinch on a trackpad,
  remembered for each connection. Makes a large remote monitor readable on a
  laptop. RDP that follows the window asks the remote computer to scale
  itself instead, so text stays sharp.
- **Amber.** Settings › Appearance offers amber as well as phosphor green,
  in light and dark. The light-mode amber is dark enough to read as text.
- **Clear message when a VNC server locks you out.** After too many failed
  sign-ins a server refuses new attempts for a while. Phosphor used to say
  "couldn't reach", which sends you looking in the wrong place.
- **Cancel an SSH connection at once.** Cancelling could take up to 15 seconds
  while the server doesn't answer.
- **VNC servers with only VeNCrypt and a self-signed certificate.** Ask
  before trusting the certificate, like Phosphor already does for server keys.

## 0.1.5 (released)

- **Files, for every kind of session.** RDP: copy files in Finder and paste
  them on the remote computer, or the other way round, or drag them onto the
  window. VNC: a Files panel over SSH to the same computer. SPICE: drag files
  into the virtual machine (with its guest agent).
- **Windows sign-in with a password works again** (Phosphor no longer offers
  RDSTLS up front, which Windows then picked and refused the password for).
  A saved user name written as `COMPUTER\user` is split as it should be.
- **Terminal right-click menu**: Copy, Paste, Select all, Clear scrollback.
- **Favourites from the card or list**: click the star. Favourites shows in
  the sidebar once something is starred.
- **Clear "Recently used"**, and the session log moved behind it (⌘Y).

## 0.1.6 (released)

- **Connect through a jump host.** Any connection (VNC, RDP, SSH or SPICE)
  can go through a saved SSH connection: Advanced → Connect through. The
  computer's name is looked up on the far side, its identity is still checked
  under its own name, and the jump host's password and host key are asked in
  the usual sign-in card.
- **Serial console.** Routers, switches, a Raspberry Pi on a USB serial cable,
  a server's serial port. Pick the adapter from a list (it's found again
  after moving to another USB socket), or type `serial` in quick connect.
  115200 8N1 by default; data bits, parity, stop bits and flow control are
  under Advanced. Send Break is in the terminal menu.

## 0.1.7 (released)

- **Export and import connections.** Take your connections to another
  computer, or share some with someone, in one `.phr` file. Choose groups or
  single connections; jump hosts come along. Saved passwords only if you ask,
  encrypted with a password you choose. Importing shows what's new and what's
  already here (replace it or keep both). Open the file by double-clicking
  it, dropping it on the list, or from Settings.
- **Amber is gone.** Phosphor green only, in light and dark.
- **Every preset on the home screen can be clicked**, also when the window is
  narrow (some tiles only answered near one edge).

## 0.1.8 (released)

- **Stronger protection for passwords in export files.** The password that
  protects saved passwords in a `.phr` file is turned into a key with
  Argon2id instead of PBKDF2, which makes guessing it far slower and more
  costly. Files from 0.1.7 still open.
- **Help choosing a strong file password.** At least 12 characters, a
  strength hint as you type, and a strong password suggested for you.

## 0.1.9 (released)

- **Support Phosphor.** A quiet link to GitHub Sponsors under
  Settings › About, and a Sponsor button on the project page.
- **Picking the first group from the list works** when adding or editing a
  connection (only typing its name did).
- **The Screen previews switch fits the Settings window** (it stuck out past
  the right edge).

## 0.2.0 (released)

- **The VNC remote screen can follow the window**, as RDP already does: a
  new choice under Display › Scaling, for servers that allow it such as
  TigerVNC and wayvnc (Raspberry Pi OS).
- **SPICE: sound.** The virtual machine's sound plays on this computer, and
  its microphone can be used (off unless you turn it on). Under Devices &
  security.
- **SPICE: several monitors.** Ask the virtual machine for up to four; the
  toolbar switches which one the window shows.
- **SPICE: a shared folder** the virtual machine opens as a drive (needs
  spice-webdavd in it, which the Windows guest tools include).
- **SPICE: self-signed certificates.** A TLS certificate this computer
  doesn't know (libvirt, oVirt, QEMU set up by hand) is shown for you to
  check, as for VNC and RDP, and remembered once you trust it.
- **Side by side.** The ⧉ button in a session's toolbar shows two live
  sessions next to each other; the one you're working in is bright, the
  other dimmed. Drag the line between them to share the space.
- **The same connections on all your computers.** Settings › Connections ›
  Keep in sync through a folder: choose one your computers share (iCloud
  Drive, Dropbox, OneDrive, a network share). Passwords stay on each
  computer.
- **RDP: several monitors.** Ask the remote computer for up to four, side
  by side; the toolbar switches which one the window shows. (xrdp keeps
  reporting the first size it was given after the window changes.)
- **RDP: printers.** Share this computer's printers with the remote
  computer, under Devices.
- **Record a session.** The ● button in the toolbar: VNC, RDP and SPICE to
  a video file (MP4 where the system can write H.264), SSH and serial to an
  asciinema file. Saved under Movies › Phosphor (Videos on Windows and
  Linux), with a link to show it when it's done.

## 0.2.1 (released)

- **Video recording on a Mac.** Recording a VNC, RDP or SPICE session to
  video didn't work on macOS: the Qt that Phosphor is built with can't
  encode the app's own pictures there, so 0.2.0 offered recording only for
  terminals on a Mac. Videos are now written with Apple's AVFoundation
  (H.264 in an MP4 file), and the ● button is back for every session.

## 0.2.2 (released)

Two small fixes in the session toolbar:

- **A clearer Ctrl+Alt+Del button.** Its icon was a keyboard, which looks
  like the button for an on-screen keyboard, so it was easy to send
  Ctrl+Alt+Del by mistake. It now shows three keys: Ctrl, with Del and Alt
  below it.
- **One full-screen button with two sessions side by side.** Each half
  showed its own full-screen button, and in full screen both showed the
  arrows to go back, while it's the whole window that goes full screen.
  Now only the right half shows it, in the window's top-right corner.

## 0.3.0 (released)

- **Play terminal recordings in Phosphor.** SSH and serial recordings
  (`.cast`, also those made with asciinema) play in Phosphor's own terminal
  screen: play and pause, a timeline to jump through the session, speed from
  ½× to 8×, and long pauses skipped. The text can be selected and copied.
  A recording opens with a double-click on the file, or with **Play** in the
  message that appears when a recording is saved.
- **Updates from within Phosphor.** Once a day Phosphor asks GitHub
  whether there's a newer release (nothing about you or your connections
  is sent; Settings › Updates turns it off or checks now). A new version is
  downloaded in the background and installed only if its signature (Ed25519,
  made when it was built) and checksum are right. A banner above the
  connection list offers **Restart to Update**, **What's New** and **Skip
  This Version**; nothing appears over a session, and with sessions open
  the update waits until you quit. On a Mac the app replaces itself, on
  Windows the installer runs silently, and on Linux the AppImage replaces
  itself. The portable Windows version only says a new version is out.
  Versions from before 0.3.0 have to be updated by hand once.

## 0.4.0 (released)

- **Show only the computers that are online.** An **Online** chip next to
  the protocol filters on the home screen hides every computer that doesn't
  answer right now. It works in every section (All, Favorites, Recently
  used, groups), in cards and list view, and together with search and the
  protocol chips. The list follows along as computers come and go, and
  Phosphor remembers the choice. When it hides everything, the empty list
  says so and offers **Show Offline Computers Too**.
- **New screenshots** in the README, and a picture of the recording player.

## 0.5.0 (released)

- **Groups you arrange by hand.** Drag connections onto a group in the
  sidebar, or use **Move to Group** in a connection's menu. Make a group with
  the **+** next to GROUPS, rename it in place (double-click, or right-click ›
  Rename) and all its connections follow, or delete it and keep its
  connections. A group you empty stays until you delete it.
- **Group field that just opens.** In the connection editor, clicking
  anywhere on Group shows the list; **New group…** lets you type a new name,
  so a typo no longer makes a group by accident.
- **Terminal toolbar without Copy and Paste.** They're in the right-click
  menu and on the usual keys.

## 1.0.0 (released)

- **Move around a zoomed-in screen.** Pan by pointing at the window's edges,
  an overview map, panning with the keyboard, and ⌥⌘0 (Ctrl+Alt+0) to switch
  between Fit and zoomed in.
- **Zoom that works with every RDP server.** It enlarges the picture; Windows
  can draw everything larger itself instead (Display › Zoom in the editor).
- **Files beside RDP and SPICE** as well as VNC, over SSH, and through a jump
  host when the session uses one.
- **A tidier window.** No ☰ menu: Export sits next to Import, the zoom
  switches are in the zoom menu, and menus have icons.
- **The same look everywhere.** Inter and JetBrains Mono come with Phosphor;
  readable contrast in light and dark.
- **Keyboard and screen readers** work on the home screen, sidebar, toolbars
  and editor.

## 1.1.0 (released)

- **Sidebar sections that fold up.** Click LIBRARY, GROUPS or LIVE to fold
  the section up, and click again to open it; a folded section shows how
  many it holds. Phosphor remembers which are folded. Dragging a connection
  onto folded GROUPS opens it, and **+** opens it for the new group. Works
  from the keyboard (Return, Space, ← and →) and with screen readers.
- **README** brought up to date: Side by Side starts from the session's
  **…** menu, and the missing keyboard shortcuts are listed.

## 1.2.0 (released)

- **Themes.** Settings › Appearance offers three: Phosphor (the default),
  Amber and Blue. Each has a light and a dark side, so System, Light and Dark
  work as before. A theme sets the colours, the fonts, the corners and small
  touches (scan lines on screen previews, how the selected sidebar row is
  marked); icons keep their shapes and take the theme's colours, and so does
  the logo at the top of the sidebar. The app's icon in the Dock, taskbar and
  Finder stays green. Switching is instant. The Settings panel stays short
  enough to fit on a laptop screen.

## 1.2.1 (released)

- **No more crash when a VNC session ends in the middle of a picture**, for
  example right after reconnecting to wayvnc.
- **wayvnc desktops that change size** keep their connection, also when the
  screen is scaled to fit.
- **RSA-AES straight away.** Without a trusted certificate, automatic VNC
  sign-in no longer starts a VeNCrypt handshake it would break off, which
  could make wayvnc 0.9.1 crash.
- **Reconnecting starts clean**: no leftover keystrokes or messages from the
  previous connection.

## 1.4.0 (released)

- **Debian packages.** `.deb` files for 64-bit Raspberry Pi OS and Debian 13
  (arm64 and amd64), built against Debian's own libraries. Phosphor says when
  there's a new version, with a link to the download.
- 1.3.0 was withdrawn; there is no such release.

## 1.5.0 (released)

- **Restart to Update in Settings.** When an update is ready and no sessions
  are open, Settings > Updates has a button that quits Phosphor, installs the
  update and opens it again.

## Later

### Getting there

- **Wake-on-LAN.** A Wake button on the card of a computer that's offline.
- **Import from other clients.** Connections from Remmina, RealVNC Viewer
  and `~/.ssh/config`. (`.rdp` files from Microsoft's Windows App already
  open in Phosphor.)

### More protocols

- **Telnet.** For older network equipment, with a clear "not encrypted" note.
- **Mosh.** SSH that survives a change of network and a sleeping laptop.
- **VNC over TLS from the first byte** ("SSL Encryption" on a Dell iDRAC,
  x11vnc `-ssl`). VeNCrypt, which starts TLS inside VNC, already works.

### Sessions

- **SPICE: USB devices** (a USB stick or security key in the virtual
  machine). Needs a driver on Windows and extra permissions on macOS, so it
  waits until that can be made painless.
- **RDP:** more testing of sound, microphone, shared folders, printers,
  several monitors and RD Gateway against different servers.
- **More than two sessions side by side**, or as tabs.

### Downloads

- **Signed and notarized downloads**, so macOS and Windows open Phosphor
  without the first-start workaround.
- **Windows and Linux** tested as thoroughly as macOS.

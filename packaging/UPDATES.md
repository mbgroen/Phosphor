# In-app updates

The `.deb` packages (`scripts/package-deb.sh`, CMake option
`PHOSPHOR_DISTRO_PACKAGE=ON`) are the exception to everything below: they never
ask GitHub and never mention a new version, because updates come through apt.
Their files are still listed in the release's signed `SHA256SUMS.txt`, which is
what Lychee Desktop's package source checks. So keep the release key and the
file names (`phosphor_<version>_<arch>.deb`) as they are.

Phosphor checks GitHub once a day for a newer release (Settings > Updates
turns this off). The check is a plain request for the public release page,
with `Phosphor/<version>` as the program name and nothing else about the
user or their connections.

## Which copies update themselves

Only builds made by `scripts/package-*.sh` (CMake option
`PHOSPHOR_SELF_UPDATE=ON`), and only where they can replace themselves:

| Platform | Updates itself when | Download |
|---|---|---|
| macOS (Apple silicon) | Phosphor.app is in a folder the user can write to (not on the disk image, not translocated) | `…-macOS-arm64.dmg` |
| Windows | installed with the setup program (there's an `Uninstall.exe`) | `…-windows-x64-setup.exe`, run with `/S` |
| Linux | it's the AppImage (`$APPIMAGE`) in a folder the user can write to | `…-linux-x86_64.AppImage` |

Everywhere else (the portable Windows folder, distribution packages, own
builds) Phosphor only says that there's a new version, with a link to it.

An update is downloaded in the background, checked, and put in place when
Phosphor quits (or right away with **Restart to Update**, which is offered
only when no sessions are open). If anything fails, the installed version
stays as it was and the app falls back to the link.

## How a download is checked

1. The release's `SHA256SUMS.txt` must carry a valid Ed25519 signature
   (`SHA256SUMS.txt.sig`, 64 bytes) from the release key. The public half is
   `kReleaseKey` in `src/core/Updater.cpp`.
2. The download must match its line in `SHA256SUMS.txt`.
3. On macOS the app taken out of the disk image must also pass
   `codesign --verify --deep --strict`.

Without a public key in the app, or without a signature on the release,
nothing is downloaded: the app only announces the release.

## The release key

The release workflow signs `SHA256SUMS.txt` with the private key in the
repository secret `UPDATE_SIGNING_KEY` (a PEM file). To make one, on your
own computer, with OpenSSL 3 or later:

```bash
openssl genpkey -algorithm ed25519 -out phosphor-update-key.pem
gh secret set UPDATE_SIGNING_KEY < phosphor-update-key.pem
openssl pkey -in phosphor-update-key.pem -pubout -outform DER | tail -c 32 | xxd -p -c 64
```

The last command prints the public key (64 hex digits): that goes into
`kReleaseKey`. Keep the PEM file somewhere safe and offline (a password
manager); never commit it. With a new key, versions that have the old public
key built in can't install updates any more, and have to be updated by hand
once.

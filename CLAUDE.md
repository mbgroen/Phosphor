# Phosphor

Remote desktop client (VNC, RDP, SPICE, SSH, serial). Qt 6 / QML / C++, built
with CMake. Version: `project(Phosphor VERSION x.y.z …)` in `CMakeLists.txt`.

## Git and releases
- Work on a branch with a pull request into `main`; never push to `main`.
- Publishing a GitHub release `vX.Y.Z` (same number as CMakeLists.txt) builds
  and attaches every download (`.github/workflows/release.yml`). Pull requests
  only check the version. `gh workflow run release.yml --ref <branch>` is a
  trial build of everything without a release.
- Add the version to `ROADMAP.md` and write release notes like the previous one.

## Lychee Desktop depends on the .deb files
Markt (github.com/mbgroen/LycheeDesktop) installs only .deb packages. Each
release must keep:
- `phosphor_<version>_arm64.deb` and `phosphor_<version>_amd64.deb`, these names
- each under 100 MB
- both in `SHA256SUMS.txt`, signed (`SHA256SUMS.txt.sig`) with the same key
  (`packaging/UPDATES.md`)
- no update check or new-version message in the .deb (updates come through apt)
- complete `Depends`: add anything loaded at run time (QML modules, plugins,
  dlopen'd libraries) to `scripts/package-deb.sh`

## Debian 13 differs from the other builds
It has Qt 6.8, FreeRDP 3.15 and a libvncclient with GnuTLS. Fixes for that go
behind `PHOSPHOR_DISTRO_PACKAGE` (or a Qt version check), so macOS, Windows and
the AppImage keep behaving as before. A successful compile proves little: a QML
property Qt 6.8 doesn't have only fails when the app starts.

## Build and test
- macOS: see "Building from source" in `README.md`.
- .deb, in a `debian:trixie` container with the repo mounted:
  `scripts/package-deb.sh --install-deps`; then in a fresh container
  `scripts/check-deb.sh dist/phosphor_<version>_<arch>.deb`.
- Tests are separate CMake targets `phosphor-<name>-test`; `README.md` lists
  them and the Docker test servers in `tests/`. `tests/vnc_auth_test.sh` locks
  out the TigerVNC server on port 5905 (restart it before reusing).

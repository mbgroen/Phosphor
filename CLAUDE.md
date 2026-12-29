# Phosphor

Remote desktop client (VNC, RDP, SPICE, SSH, serial). Qt 6 / QML / C++, built
with CMake. Version: `project(Phosphor VERSION x.y.z …)` in `CMakeLists.txt`.

## Git and releases
- Work on a branch with a pull request into `main`; never push to `main`.
- A release: make a draft with the notes (`gh release create vX.Y.Z --draft
  --title "Phosphor X.Y.Z" --notes-file …`), then push the tag `vX.Y.Z` (same
  number as CMakeLists.txt) on `main`. That builds every download, adds them to
  the draft and then publishes it (`.github/workflows/release.yml`). Don't
  publish the draft yourself: Phosphor would see a release without downloads.
  If GitHub has no Mac free, the build fails: `gh run rerun <id> --failed`.
  Pull requests only check the version. `gh workflow run release.yml --ref <branch>` is a
  trial build of everything without a release.
- Add the version to `ROADMAP.md` and write release notes like the previous one.
- 1.3.0 was released and withdrawn. Don't reuse the number; the Debian packages
  came back in 1.4.0.

## Debian packages (.deb)
- Each release has `phosphor_<version>_arm64.deb` and `_amd64.deb`, for Debian 13
  and Raspberry Pi OS based on it. Anything loaded at run time (QML modules,
  plugins, dlopen'd libraries) must be added to `RUNTIME` in `scripts/package-deb.sh`.
- They announce a new version but don't install it (no `PHOSPHOR_SELF_UPDATE`).
- Debian 13 has Qt 6.8, FreeRDP 3.15 and a libvncclient with GnuTLS. Fixes for
  that go behind `PHOSPHOR_DISTRO_PACKAGE` (or a Qt version check), so the other
  builds stay as they are. A QML property Qt 6.8 lacks only fails at startup.

## Build and test
- macOS: see "Building from source" in `README.md`.
- .deb, in a `debian:trixie` container with the repo mounted:
  `scripts/package-deb.sh --install-deps`; then in a fresh container
  `scripts/check-deb.sh dist/phosphor_<version>_<arch>.deb`.
- Tests are separate CMake targets `phosphor-<name>-test`; `README.md` lists
  them and the Docker test servers in `tests/`. `tests/vnc_auth_test.sh` locks
  out the TigerVNC server on port 5905 (restart it before reusing).

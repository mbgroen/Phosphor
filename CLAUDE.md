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
- 1.3.0 was released and withdrawn (Debian packages, dropped). Don't reuse the
  number: copies of 1.3.0 only update to something higher, so the next release
  is at least 1.3.1.

## Build and test
- macOS: see "Building from source" in `README.md`.
- Tests are separate CMake targets `phosphor-<name>-test`; `README.md` lists
  them and the Docker test servers in `tests/`. `tests/vnc_auth_test.sh` locks
  out the TigerVNC server on port 5905 (restart it before reusing).

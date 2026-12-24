# Release notes template

Copy this file to `docs/releases/vX.Y.Z.md` before tagging and replace every
placeholder. Do not add an H1 release title: GitHub renders the release title
from the annotated tag. Start the file with `## Highlights`, remove sections
that have no entries, and list user-visible fixes under the module that owns
them.

## Highlights

- Highest-impact firmware, flasher GUI or tooling changes in this release.

## OpenLCR firmware

### Added

- New firmware feature, screen or protocol behavior.

### Changed

- Behavior or performance change that is not a pure bug fix.

### Fixed

- Bug fix with the affected screen, mode or protocol path.

## Flasher GUI

### Added

- New flasher GUI control, workflow or packaging support.

### Changed

- Flasher GUI behavior or layout change.

### Fixed

- Flasher GUI validation, port-selection, progress or safety fix.

## Tooling, updater and build

- Changes to `tools/openlcr.py`, builder, carrier packaging/flasher, hardware
  test scripts, documentation or CI/release automation.

## Included artifacts

| File | Description | Size | SHA-256 |
| --- | --- | ---: | --- |
| `openlcr.bin` | Raw firmware image | `<size>` B | `<sha256>` |
| `openlcr-usb.bin` | Stock-format USB carrier | `<size>` B | `<sha256>` |
| `openlcr-tools-vX.Y.Z.zip` | Python builder/updater/flasher bundle | `<size>` B | `<sha256>` |
| `openlcr-flasher-linux-x86_64.tar.gz` | Standalone Linux flasher GUI | `<size>` B | `<sha256>` |
| `openlcr-flasher-windows-x86_64.exe` | Standalone Windows flasher GUI | `<size>` B | `<sha256>` |

`SHA256SUMS` covers every attached file. All artifacts are built from the
tagged source by the release workflow.

## Flashing and first boot

- Inspect and dry-run the image before flashing.
- Every flash erases calibration and settings.
- On first boot, keep all three sockets empty for open-socket calibration, or
  short-press ZENER/MODE to skip and save safe defaults.
- The CH341 USB bridge is generic. Verify the exact port and confirm the tested
  device; see the [recovery guide](recovery.md).

## Verification

- Automated tests and CI results.
- Hardware validation scope and any remaining caveats.
- Build date and release toolchain.

## Credits

- Contributor names, handles and original commit/fork references where
  applicable.

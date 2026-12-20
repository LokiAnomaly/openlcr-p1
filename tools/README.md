# Tooling

All OpenLCR-P1 tooling goes through one command-line entry point:
`tools/openlcr.py`. It builds the firmware, inspects images, packages USB
carriers, lists serial ports and transfers firmware.

The internal modules are kept separate by responsibility:

| Path | Role |
| --- | --- |
| `tools/openlcr.py` | User-facing CLI (`build`, `inspect`, `package`, `ports`, `flash`). |
| `tools/builder.py` | Clang + LLD firmware builder backend. |
| `tools/flasher.py` | Image validation, FNIRSI update framing, carrier packaging, Linux serial transport and ACK handling. |
| `Makefile` | Shortcuts for `build`, `package`, `test` and `clean`. |
| `firmware/` | C firmware sources, linker script and firmware developer guide. |
| `tests/` | Host logic, build reproducibility, updater protocol, packaging and companion parser tests. |

## Requirements

- Python 3.11+
- Clang 16 and `ld.lld` targeting `thumbv6m-none-eabi` for `build`
  (Xilinx Vivado 2025.2 is auto-detected, or set `OPENLCR_CLANG` and
  `OPENLCR_LLD`)
- Linux for `ports` and `flash` (CH341 discovery uses sysfs and the serial
  backend uses `termios`)

## Commands

### Build

```bash
make build
# or
python3 tools/openlcr.py build
```

The default output directory is `artifacts/v29/`, producing `openlcr.bin`,
`openlcr.elf` and `openlcr.map`. Pass a directory to write elsewhere, and
`--build-date "Dec 20 2026"` to pin the build date for reproducible releases.

### Inspect

```bash
python3 tools/openlcr.py inspect artifacts/v29/openlcr.bin
python3 tools/openlcr.py inspect APP_LCR-P1-EN_V1.2.0_261111.bin
```

`inspect` auto-detects the exact stock v1.2.0 image versus an OpenLCR raw
image, validates the vector table and layout, prints size/hash/vectors and the
carrier plan, and never opens a serial port.

### Package

```bash
make package
# or
python3 tools/openlcr.py package artifacts/v29/openlcr.bin \
    --output artifacts/v29/openlcr-usb.bin
```

`--stock` overrides the default bundled `APP_LCR-P1-EN_V1.2.0_261111.bin`
baseline. The output file is replaced atomically; the command refuses to use
the input image path as the output path.

- A stock v1.2.0 image is packaged unchanged for recovery; its final page is
  preserved.
- An OpenLCR image is padded to the 59,324-byte stock carrier size with the
  final persistence page erased (`0xFF`). The carrier contains 116 packets.
  First boot after flashing therefore runs open-socket calibration once.

### Ports

```bash
python3 tools/openlcr.py ports
```

Lists `/dev/ttyUSB*` devices without opening them and marks CH341-family
candidates. A CH341 bridge is generic and does not identify the attached
device model.

### Flash

```bash
python3 tools/openlcr.py flash artifacts/v29/openlcr.bin --dry-run
python3 tools/openlcr.py flash artifacts/v29/openlcr.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

`--dry-run` validates the image, builds the carrier in memory and prints the
plan without touching a serial port. A real transfer requires both an explicit
`--port` and `--confirm-test-device`, verifies the CH341 bridge
(`1a86:7523`) and shows block progress while sending.

The bootloader ACK rule only checks reply bytes at indices 1–2 (`55 03`). There
is no host read-back or verified CRC exchange, so an ACK does not prove flash
contents. If a transfer is interrupted, inspect the tester before retrying; do
not immediately power-cycle or retransmit.

OpenLCR images are accepted structurally without a firmware hash allowlist.
The stock v1.2.0 image remains pinned by length and SHA-256 for the carrier
baseline and stock recovery. Flashing an OpenLCR image erases the persistence
page, so calibration does not survive a reflash.

## Makefile shortcuts

```bash
make build      # build artifacts/v29/openlcr.bin
make package    # build and package artifacts/v29/openlcr-usb.bin
make test       # run the full host test suite
make clean      # remove artifacts and __pycache__ directories
```

Flashing is intentionally not a Makefile target; it stays an explicit
`tools/openlcr.py flash` command with port selection and confirmation.

## Tests

`make test` runs `python3 -B -m unittest discover -s tests -v`, covering C host
logic, reproducible firmware builds, framing across all remainders, ACK
matching, dry-run behavior, carrier packaging, CLI validation and the
companion record parser.

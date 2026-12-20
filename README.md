# OpenLCR-P1

Open-source replacement firmware and tooling for the **FNIRSI LCR-P1**
component tester (NSING N32G032, Cortex-M0, 128×128 LCD).

The project started as reverse engineering of the stock v1.2.0 firmware and now
provides a standalone C11 firmware with stock-style measurements, a Tools menu,
IR decoding, Zener/voltage mode, manual Continuity/Live-R/Potentiometer modes
and experimental DHT11/DHT22 support.

> **Status:** OpenLCR v0.12.0 / build v29. Single standard profile:
> **57,775 B** raw (`SHA-256 a1cb5dcd…e19339`, reset `0x0800DED1`), leaving
> 1,105 B below the persistence page (`0x0800FE00`). Flashing is always an
> explicit, port-selected, confirmed operation.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/c/` | Active C11 firmware organized by domain: `include/` and `src/` contain `board/`, `measure/`, `storage/`, `ui/`, `ir/` and `system/`; plus `lang/` and linker scripts. |
| `firmware/README.md` | Firmware developer guide, configuration, memory map and safety rules. |
| `tools/openlcr.py` | Unified CLI for building, inspecting, packaging, port discovery and flashing. |
| `tools/builder.py` | Clang + LLD firmware builder backend for the single standard profile. |
| `tools/flasher.py` | Image validation, FNIRSI update framing, carrier packaging and USB transfer. |
| `docs/tooling.md` | Tooling guide: commands, requirements, hashes and safety behavior. |
| `companion/measurements.py` | Parser/CSV exporter for the proposed `OpenLCR/1` serial record format. |
| `tests/` | Host logic, build-reproducibility, updater, packaging and parser tests. |
| `docs/` | Architecture, hardware/RE notes, measurement algorithms, recovery, roadmap and companion protocol. |
| `artifacts/` | Generated build outputs (git-ignored). |
| `APP_LCR-P1-EN_V1.2.0_261111.bin` | Official FNIRSI stock v1.2.0 firmware sample bundled for the update carrier baseline, offline packaging and tests. |

## Quick start

Requirements: Python 3.11+, Clang 16 and `ld.lld` targeting `thumbv6m-none-eabi`
(the build script auto-detects Xilinx Vivado 2025.2 Clang/LLD, or set
`OPENLCR_CLANG` / `OPENLCR_LLD`). The official stock v1.2.0 sample is bundled
for packaging and flash-size tests.

```bash
make build       # standard v29 -> artifacts/v29/openlcr.bin
make package     # build and package artifacts/v29/openlcr-usb.bin
make test        # host + build + updater + parser tests
```

The unified tool covers the same steps directly:

```bash
python3 tools/openlcr.py build
python3 tools/openlcr.py inspect artifacts/v29/openlcr.bin
python3 tools/openlcr.py package artifacts/v29/openlcr.bin \
    --output artifacts/v29/openlcr-usb.bin
python3 tools/openlcr.py ports
```

An explicit transfer requires a serial port and `--confirm-test-device`; the
tool accepts any structurally valid OpenLCR image, writes the final
persistence page as erased (`0xFF`) and verifies the CH341 bridge
(`1a86:7523`):

```bash
python3 tools/openlcr.py flash artifacts/v29/openlcr.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

Only run this on a confirmed test device after reading
[docs/recovery.md](docs/recovery.md). See [docs/tooling.md](docs/tooling.md)
for the full command reference.

## Documentation

- [Firmware architecture](docs/architecture.md) and
  [memory map](docs/memory-map.md)
- [Firmware developer guide](firmware/README.md)
- [Tooling guide](docs/tooling.md)
- [Recovery and calibration safety](docs/recovery.md)
- [Hardware pinout](docs/hardware-pinout.md) and
  [MCU identification](docs/mcu-identification.md)
- [Measurement algorithms](docs/measurement-algorithms.md)
- [Input, power and display](docs/input-and-power.md)
- [RAM map and diagnostics](docs/ram-and-diagnostics.md)
- [Updater/bootloader protocol](docs/bootloader-protocol.md)
- [USB companion protocol](docs/usb-companion.md)
- [Feature feasibility](docs/feature-feasibility.md)
- [Roadmap](docs/roadmap.md)

## Safety

- Calibration and settings live in one CRC-32 protected record on the final
  flash page `0x0800FE00–0x08010000`; the application occupies
  `0x08001800–0x0800FE00`. Each reflash leaves that page erased, so
  calibration runs once on first boot.
- Always keep a known-good stock BIN and follow
  [docs/recovery.md](docs/recovery.md) before flashing a modified image.

## Stock firmware sample

`APP_LCR-P1-EN_V1.2.0_261111.bin` is the official FNIRSI LCR-P1 v1.2.0 update
file, included unchanged as the carrier baseline and reverse-engineering
reference. It remains vendor firmware; see [LICENSE](LICENSE) for the
OpenLCR-P1 project license.

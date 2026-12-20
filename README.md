# OpenLCR-P1

Clean-room open-source replacement firmware and tooling for the **FNIRSI LCR-P1**
component tester (NSING N32G032, Cortex-M0, 128×128 LCD).

The project started as reverse engineering of the stock v1.2.0 firmware and now
provides a standalone C11 firmware with stock-style measurements, a Tools menu,
IR decoding, Zener/voltage mode, manual Continuity/Live-R/Potentiometer modes
and experimental DHT11/DHT22 support.

> **Status:** OpenLCR v0.12.0 / build v29. The standard build is
> **58,222 B** raw (`SHA-256 d366076c…2800e5`, reset `0x0800E0CD`), leaving
> 146 B below the safe persistence page. The tester currently runs the
> experimental full-flash build (`56,906 B`,
> `SHA-256 88713978…c4f86c`) described in [docs/roadmap.md](docs/roadmap.md).
> Flashing is always an explicit, port-selected, confirmed operation.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/c/` | Active C11 firmware organized by domain: `include/` and `src/` contain `board/`, `measure/`, `storage/`, `ui/`, `ir/` and `system/`; plus `lang/` and linker scripts. |
| `firmware/build.py` | Clang + LLD build script (standard and `--full-flash` profiles). |
| `firmware/flash.py` | Offline carrier packaging and confirmed USB transfer helper. |
| `firmware/README.md` | Firmware developer guide, configuration, memory map and safety rules. |
| `lcrp1.py` | Unmodified FNIRSI updater used for USB protocol framing/transfer. |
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
make full-flash  # experimental full-flash -> artifacts/v29-full/openlcr.bin
make test        # host + build + updater + parser tests
```

Package the standard image into the 59,324-byte USB carrier (never uploads
without `--port`):

```bash
python3 firmware/flash.py APP_LCR-P1-EN_V1.2.0_261111.bin \
    artifacts/v29/openlcr.bin --output artifacts/v29/openlcr-usb.bin
```

An explicit transfer additionally requires a serial port and
`--confirm-test-device`; the helper verifies the CH341 bridge (`1a86:7523`)
and refuses unreviewed firmware hashes:

```bash
python3 firmware/flash.py APP_LCR-P1-EN_V1.2.0_261111.bin \
    artifacts/v29/openlcr.bin --port /dev/ttyUSB0 --confirm-test-device
```

Only run this on a confirmed test device after reading
[docs/recovery.md](docs/recovery.md).

## Documentation

- [Firmware architecture](docs/architecture.md) and
  [memory map](docs/memory-map.md)
- [Firmware developer guide](firmware/README.md)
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

- Standard builds never erase or program the stock calibration page
  `0x0800FE00–0x08010000`; custom calibration/settings live on the safe page
  `0x0800FC00`.
- The experimental `--full-flash` profile is a separate, explicitly selected
  build and packaging mode. See the roadmap for the planned single-page
  persistence redesign before using it as a long-term layout.
- Always keep a known-good stock BIN and follow
  [docs/recovery.md](docs/recovery.md) before flashing a modified image.

## Stock firmware sample

`APP_LCR-P1-EN_V1.2.0_261111.bin` is the official FNIRSI LCR-P1 v1.2.0 update
file, included unchanged as the carrier baseline and reverse-engineering
reference. It remains vendor firmware; see [LICENSE](LICENSE) for the
OpenLCR-P1 project license.

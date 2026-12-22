# OpenLCR-P1

Open-source replacement firmware for the **FNIRSI LCR-P1** component tester
(NSING N32G032, Cortex-M0, 128x128 LCD), plus Linux build/flash tooling.

OpenLCR replaces the stock v1.2.0 application with a standalone C11 firmware
that keeps the tester's stock-style measurements and adds a Tools menu,
manual Continuity/Live-R/Potentiometer/DHT modes, Zener Diode mode,
multi-protocol IR decoding, and an explicit **PC Mode** with a compact binary
USB serial protocol.

> **Current build (v1.1.0, 2026-12-22):** raw firmware **57,526 bytes**,
> reset `0x0800DFF5`, SHA-256
> `6bc24589c867b4bc0d84bd2f655faefcf5e7966e72127f494e06302013fe57b0`,
> **1,354 bytes free** below the persistence page. USB carrier: 59,324 bytes,
> SHA-256 `f3538e720f2231cba00f67e863287fc14742594363765f973ba92bd806eb4ae0`
> (reproducible with `OPENLCR_BUILD_DATE="Dec 22 2026"`). The v1.1.0 manual
> timing changes were hardware-verified on the flashed candidate (100 kOhm
> resistor read as 100.6–100.7 kOhm; Live R ~6.8 Hz), with the full 216-check
> PC-link regression passing on the unchanged protocol path. Flashing is
> always explicit, port-selected and confirmed.

## Read this before flashing

- Flashing replaces the tester firmware. Keep the bundled stock image
  `APP_LCR-P1-EN_V1.2.0_261111.bin` somewhere safe; it is also the recovery
  image.
- Every flash erases the tester's calibration/settings page (`0x0800FE00`), so
  the first boot after flashing asks for open-socket calibration again.
- The USB bridge is a generic CH341 (`1a86:7523`). The tool cannot identify
  the model; only flash a confirmed LCR-P1 test unit you are willing to
  recover.
- There is no host read-back or firmware checksum exchange in the stock
  updater protocol. The bootloader acknowledgement proves transfer was
  accepted, not that flash contents were independently verified.
- If a transfer fails, **do not immediately retry or power-cycle in a loop**.
  Follow the [recovery guide](docs/recovery.md) carefully.

## What you need

- An FNIRSI LCR-P1 and a **data-capable** USB cable.
- Linux (the tooling uses Linux `termios` and sysfs; Windows is not supported
  by the included CLI).
- Python 3.11+ to run the flash/build tooling.
- To build firmware: Clang 16 and `ld.lld` for `thumbv6m-none-eabi`
  (Xilinx Vivado 2025.2 is auto-detected, or set `OPENLCR_CLANG` /
  `OPENLCR_LLD`). Flashing a prebuilt image does not need a compiler.
- Optional: `gcc` for the host C logic test.

## Quick start: build and flash

Run commands from the repository root.

```bash
# 1. Run the tests and build the firmware
make test
make build

# 2. Inspect the image without touching the tester
python3 tools/openlcr.py inspect artifacts/openlcr.bin

# 3. Check the flash plan and the serial port (no data sent)
python3 tools/openlcr.py flash artifacts/openlcr.bin --dry-run
python3 tools/openlcr.py ports
```

### Put the tester into upgrade mode

1. Disconnect USB and power the tester off.
2. Hold the **ZENER/MODE** button.
3. Press **TEST**, then connect USB while following the upgrade-entry sequence
   (see [recovery.md](docs/recovery.md) for the detailed walkthrough).
4. The CH341 should appear as `/dev/ttyUSB0` (or another `/dev/ttyUSB*`).
   If permission is denied, ensure your user is in the `dialout` group and log
   out/in again.

Flash only after confirming the port and reading the recovery guide:

```bash
python3 tools/openlcr.py flash artifacts/openlcr.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

Wait for all 116 packets and the bootloader acknowledgement. The tester then
restarts into first-boot calibration.

### First boot: open-socket calibration

Keep all three sockets **empty** and let the tester settle.

- The LCD shows `Calibration page` / `Remove all parts` / `Keep sockets open`.
- Let the open-socket check complete (three consecutive open readings) to save
  a fresh calibration, **or** short-press **ZENER/MODE** to skip and save safe
  defaults for now.
- Later you can recalibrate from **Tools -> Calibration -> TEST**.
- Settings and calibration both live on the final flash page; a reflash erases
  them again.

## Using the tester

The two main buttons are **TEST** and **MODE/ZENER**; the side switch selects
component mode (low) or IR mode (high).

- **Measure a component:** insert it in component mode and press **TEST**.
- **Zener Diode mode:** short-press **MODE/ZENER** in idle to toggle Zener mode,
  then press **TEST** to measure `Vz`.
- **Tools menu:** hold **MODE/ZENER** for about 1 second in idle.
  - **TEST** = OK / open / edit / toggle.
  - **ZENER/MODE** = next item (hold for continuous scroll).
  - **Long TEST** = back one level; on the Tools list it returns home; at home
    it powers the tester off.
  - Tools includes **Measurements** (Continuity, Live R, Potentiometer, DHT),
    Threshold, Buzzer, Auto-off, **Calibration**, **Diagnostics**, **PC Mode**,
    **Restore defaults** and **About**.
- **IR mode:** flip the side switch to IR. Short **MODE/ZENER** cycles waveform
  -> IR Info -> IR History. Short **TEST** on IR History clears history.
- **Manual modes:** opened from Tools -> Measurements. **TEST** toggles
  Hold/Resume; **long MODE/ZENER** opens Tools and stops the function.

## PC Mode (USB serial companion link)

PC Mode is an explicit mode entered from **Tools -> PC Mode**. It is never
automatic and normal standalone serial is silent.

1. On the tester, open **Tools** (long ZENER/MODE), move to **PC Mode**
   (six short presses from the top of the list) and press **TEST**. The LCD
   shows the centered `PC Mode` label inside a frame.
2. On Linux, open the CH341 serial port at **115200 8N1** and use the compact
   binary v1 protocol documented in
   [docs/protocols/usb-companion.md](docs/protocols/usb-companion.md).
   Start with `HELLO` (protocol major 1) and verify the `OLCR` magic.
3. The host can request component/Zener acquisitions, manual/DHT/Pot values,
   IR snapshots/history, diagnostics, calibration read, settings read/write and
   bounded raw engine chunks.
4. Leave PC Mode with `SESSION_END` (the device replies first) or by holding
   **TEST** for about 1.5 seconds. Long TEST returns to standalone idle rather
   than powering off.

In PC Mode, buttons other than long TEST are ignored, while normal button-press
feedback still follows the Buzzer setting. LCD updates and result/IR/manual
beeps are suppressed, auto-off is paused, and low-battery supervision is
disabled because the tester is USB-powered. The firmware opens
USART1 (including its APB2 clock), its IRQ28 RX ring and the PA9/PA10 pin mux
only while PC Mode is active, and shuts them down on exit.

A separate PC-side GUI/CLI companion application is **not included** in this
repository; the protocol contract and firmware side are complete and have been
exercised on hardware. The superseded `OpenLCR/1` text prototype parser was
removed in v1.0.0 to keep the repository aligned with the binary v1 contract.

## Recover or restore stock firmware

The bundled `APP_LCR-P1-EN_V1.2.0_261111.bin` is the exact stock v1.2.0 image.
With the tester in upgrade mode, restore it with:

```bash
python3 tools/openlcr.py flash APP_LCR-P1-EN_V1.2.0_261111.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

Read [docs/recovery.md](docs/recovery.md) first for the full step-by-step
upgrade-mode, permission, calibration and interrupted-transfer guidance.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/c/` | C11 firmware: `include/` and `src/` contain `board/`, `measure/`, `storage/`, `ui/`, `ir/`, `pc/` and `system/`, plus the linker script. English UI strings are centralized in `include/ui/ui_strings.h`. |
| `firmware/README.md` | Firmware developer guide: layout, configuration, runtime, PC Mode and safety rules. |
| `tools/openlcr.py` | Unified CLI: `build`, `inspect`, `package`, `ports`, `flash`. |
| `tools/builder.py` | Clang + LLD firmware builder backend. |
| `tools/flasher.py` | Image validation, FNIRSI update framing and USB transfer. |
| `tools/pc_mode_hw_test.py` | Optional hardware regression script for PC Mode (requires the tester in PC Mode). |
| `tools/README.md` | Tooling guide and flashing walkthrough. |
| `Makefile` | Shortcuts: `build`, `package`, `test`, `clean`. |
| `docs/` | Firmware, hardware, protocol and project reference documents. |
| `docs/README.md` | Documentation index. |
| `tests/` | Host logic, build reproducibility, updater, protocol codec and docs tests. |
| `artifacts/` | Generated build output (git-ignored). |
| `APP_LCR-P1-EN_V1.2.0_261111.bin` | Official FNIRSI stock v1.2.0 image used as carrier baseline and recovery image. |

## Development

```bash
make build       # artifacts/openlcr.bin
make package     # artifacts/openlcr-usb.bin
make test        # host + build + updater + docs tests
```

See [docs/development.md](docs/development.md) for the change loop, build
constraints, version release steps and commit guidelines.

## Documentation

- [Documentation index](docs/README.md) — full index by topic
- [Recovery and calibration safety](docs/recovery.md) — upgrade mode, flashing, recovery
- [Firmware developer guide](firmware/README.md) — architecture, configuration, runtime
- [Tooling guide](tools/README.md) — CLI reference and troubleshooting
- [PC-link companion protocol](docs/protocols/usb-companion.md) — binary wire contract
- [Development workflow](docs/development.md)

## Stock firmware sample and license

`APP_LCR-P1-EN_V1.2.0_261111.bin` is the official FNIRSI LCR-P1 v1.2.0 update
image, included unchanged as the carrier baseline and reverse-engineering
reference. It remains vendor firmware; see [LICENSE](LICENSE) for the
OpenLCR-P1 project license.

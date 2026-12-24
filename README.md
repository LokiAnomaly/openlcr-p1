# OpenLCR-P1

Open-source replacement firmware and tooling for the **FNIRSI LCR-P1** component
tester (NSING N32G032, Cortex-M0, 128×128 LCD).

OpenLCR is a standalone C11 firmware that replaces the stock application with
stock-style measurements and adds a Tools menu, Continuity / Live R /
Potentiometer / DHT manual modes, Zener Diode mode, multi-protocol IR decoding,
and an optional **PC Mode** with a compact binary USB serial protocol. The
included Python tooling runs on Linux and Windows.

> **Independent community project.** OpenLCR is not affiliated with, sponsored
> by, or endorsed by FNIRSI. The project is provided under the [MIT License](LICENSE).
> Flashing modifies your tester and is done entirely at your own risk.

## OpenLCR vs. stock firmware

OpenLCR is not a different analog front end: it keeps the stock measurement
flow, ZIF/pinout result presentation where practical, and hardware timing
baseline. It replaces the closed stock application with an open, auditable C11
implementation and adds bench, connectivity and recovery capabilities around
that measurement core.

| Area | Stock FNIRSI v1.2.0 firmware | OpenLCR |
| --- | --- | --- |
| Source and build | Closed vendor binary | Open-source C11 firmware built with standard Clang/LLD; reproducible pinned-date builds and automated tests |
| Component measurements | Stock automatic classification and result screens | Reuses the recovered stock measurement order, calibration path and result layout where practical; keeps a single standard firmware profile |
| Manual bench modes | No dedicated live Continuity / Live R / Potentiometer / DHT tools | Transient Continuity, Live R, Potentiometer and DHT11/DHT22 modes with Hold/Resume, dedicated Info pages and active-pair fast sampling for Continuity/Live R |
| Zener testing | Stock Zener path | Dedicated Zener Diode mode with explicit idle/measure/result screens, saturation handling and reverse-insertion warning |
| IR | Stock IR decode screens | Multi-protocol IR decoding (including NEC, Samsung, Sony, RC5 and RC6) with waveform, Info, History, duplicate-frame suppression and reset |
| Menus and settings | Limited stock menu workflow | Tools menu with Measurements, Threshold, Buzzer, Auto-off, Calibration, Diagnostics, PC Mode, Restore defaults and About; saved settings share the protected persistence page with calibration |
| Calibration | Stock short-connector calibration flow | Open-socket calibration flow with validation, defaults fallback and safer retention of a previous valid calibration on failed recalibration |
| USB / PC integration | Stock diagnostic serial path | Explicit opt-in **PC Mode** using USART1 and an IRQ28 RX ring: compact binary v1 protocol for control, results, manual/DHT/Pot values, IR snapshots/history, diagnostics, read-only calibration and bounded raw engine snapshots |
| Host tooling | Vendor updater workflow | Cross-platform Python CLI and lightweight Tkinter flasher GUI: validation, dry-run, carrier packaging, explicit port/device confirmation and stock recovery |
| Safety and power behavior | Stock power latch, backlight and low-battery handling | Retains PA8 power latch and PB9 backlight behavior; adds two-sample low-battery filtering, Hold handling, bounded serial RX and clearly documented calibration/settings persistence |

Both firmwares use the same physical acquisition hardware and share the
vendor bootloader/update protocol; OpenLCR does not add flash read-back or
independent checksum verification. See [docs/protocols/bootloader.md](docs/protocols/bootloader.md)
and the [recovery guide](docs/recovery.md) for those boundaries.

## What OpenLCR improves, and why it is worth using

- **Open and inspectable:** the application, linker script, calibration and
  PC-link protocol are source-available and covered by host/firmware tests.
  You can audit behavior, rebuild the image, or adapt it instead of treating
  the tester as a closed black box.
- **More useful on the bench:** live Continuity, Live R, Potentiometer and DHT
  modes, a dedicated Zener screen, clearer calibration feedback and organized
  Tools menu turn the tester into a more practical bench companion while
  keeping stock-style component measurements.
- **Faster manual checks:** Continuity/Live R use an active-pair fast path with
  periodic full-pair rescans and skip unused probe samples on the
  low-resistance path; the persistent/result pages use compact partial
  redraws so readings update smoothly.
- **Real PC connectivity when requested:** PC Mode is explicit and inert in
  standalone use, but when enabled it exposes a bounded binary protocol for
  automation, diagnostics, live manual values, IR history and raw engine
  snapshots. The included Linux/Windows CLI and flasher GUI make firmware
  updates reproducible and less error-prone.
- **Clear recovery and safety rules:** stock recovery image support, explicit
  port/device confirmation, dry-run inspection, open-socket calibration,
  persistence behavior and risk warnings are documented rather than implicit.
- **Better diagnostics:** readable build/version metadata, image layout and
  vector checks, carrier packaging, hardware regression scripts and CI ensure
  changes are testable before they reach a tester.

Known scope boundaries are documented in the [roadmap](docs/project/roadmap.md):
this remains a community firmware project, not a certified metrology
instrument, and analog accuracy, external fixtures, recovery read-back and
several optional modes still require hardware characterization or remain
deferred.

## Read this before flashing

**Please read these risks first.** OpenLCR is a community firmware replacement,
not an official FNIRSI update. By flashing, you accept the following:

- **Flashing can brick your tester.** If a transfer is interrupted, power is
  lost, the wrong port or device is selected, or an error occurs, the tester
  may not boot normally. Recovery depends on the stock bootloader and a
  known-good stock image, and recovery is **not guaranteed**. Only flash a
  tester you are prepared to recover or replace.
- **Every flash erases calibration and settings.** The final flash page holds
  both the calibration data and saved settings. After flashing, the first boot
  runs open-socket calibration again. Keep **all three sockets empty** during
  calibration, or short-press **ZENER/MODE** to skip it and save safe defaults.
- **There is no firmware read-back or verified checksum in the stock updater
  protocol.** The bootloader acknowledgement only confirms its narrow vendor
  reply rule; it does **not** prove that the firmware was written correctly.
- **Do not disconnect USB during a transfer.** If a transfer fails or stalls,
  do not repeatedly retry or power-cycle in a loop. Inspect the tester and
  follow the [recovery guide](docs/recovery.md).
- **The CH341 USB bridge is generic.** It cannot identify the tester model.
  Verify the exact serial port yourself and use `--port` and
  `--confirm-test-device`; never flash an unrelated device.
- **Measurements are not a certified instrument reference.** Calibration,
  component classification, manual modes, DHT/Potentiometer support, IR
  decoding, and PC Mode behavior can contain limitations or inaccuracies. Test
  against known components before relying on results. Do not use OpenLCR for
  safety-critical, medical, or other high-risk decisions.
- **No warranty.** The firmware and tooling are provided “as is” under the MIT
  License, without warranty of any kind. Flash and use them at your own risk.

Before flashing, keep a known-good copy of the bundled stock image
`APP_LCR-P1-EN_V1.2.0_261111.bin` somewhere safe and read
[docs/recovery.md](docs/recovery.md).

## Quick start

Prefer a graphical flasher? The repository includes a small Tkinter utility:
`python3 tools/flasher_gui.py` on Linux, or `py tools\flasher_gui.py` on
Windows (also available as `tools/openlcr.py gui`). See the
[Flasher GUI](tools/README.md#flasher-gui) section for details.

### Option A — Flash a prebuilt release (no compiler needed)

Ready-to-flash builds are available on the
[GitHub Releases page](https://github.com/lefterisgar/openlcr-p1/releases/latest).
Download the raw firmware image `openlcr.bin` from the latest release. You
only need:

- a Linux or Windows PC with Python 3.11+
- a **data-capable** USB cable
- the repository’s flashing tool (`tools/openlcr.py`), or the packaged
  `openlcr-tools-vX.Y.Z.zip` when included in the release
- the download file, for example `~/Downloads/openlcr.bin`

The commands below use Linux paths; Windows users should read the
[Windows notes](#windows) for `py`, `COM` port, and PowerShell equivalents.

If you do not already have the repository, clone it (no compiler is needed
just to flash):

```bash
git clone https://github.com/lefterisgar/openlcr-p1.git
cd openlcr-p1
```

Check the downloaded image before touching the tester:

```bash
python3 tools/openlcr.py inspect ~/Downloads/openlcr.bin
python3 tools/openlcr.py flash ~/Downloads/openlcr.bin --dry-run
```

#### Put the tester into upgrade mode

1. Disconnect USB and power the tester off.
2. Hold the **ZENER/MODE** button.
3. Press **TEST** while holding **ZENER/MODE**.
4. Connect USB, then release the buttons.
5. Check which serial port appeared:

```bash
python3 tools/openlcr.py ports
```

The CH341 bridge normally appears as `/dev/ttyUSB0`. If permission is denied,
ensure your user is in the `dialout` group and log out and back in:

```bash
sudo usermod -aG dialout "$USER"
```

#### Flash the firmware

Replace `/dev/ttyUSB0` with the exact port found above:

```bash
python3 tools/openlcr.py flash ~/Downloads/openlcr.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

Wait for all **116 blocks** and the bootloader acknowledgement. **Do not
unplug the tester during the transfer.** When the transfer finishes, the
tester restarts into its first-boot calibration flow.

#### First boot: open-socket calibration

Keep **all three sockets empty** and let the tester settle:

- The LCD shows `Calibration page` / `Remove all parts` / `Keep sockets open`.
- Let the open-socket check finish to save a fresh calibration, **or**
  short-press **ZENER/MODE** to skip it and save safe defaults for now.
- You can recalibrate later from **Tools → Calibration → TEST**.
- Settings and calibration live in the same flash record; every reflash erases
  them again.

### Option B — Build from source

Building requires Linux or Windows, Python 3.11+, Clang and `ld.lld` for
`thumbv6m-none-eabi` (LLVM 16 is the CI baseline; newer releases also build,
or set `OPENLCR_CLANG` / `OPENLCR_LLD`). Flashing a prebuilt image does not
need the compiler. See the [Windows notes](#windows) for Windows-specific
setup.

```bash
git clone https://github.com/lefterisgar/openlcr-p1.git
cd openlcr-p1
make test          # host logic, PC-link, build and packaging tests
make build         # produces artifacts/openlcr.bin
make package       # optional: builds artifacts/openlcr-usb.bin
```

Then inspect and flash `artifacts/openlcr.bin` using the same tester steps
above:

```bash
python3 tools/openlcr.py inspect artifacts/openlcr.bin
python3 tools/openlcr.py flash artifacts/openlcr.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

For all commands, troubleshooting, and exit codes, see
[tools/README.md](tools/README.md).

## Windows

The main quick-start commands are written for Linux. On Windows:

- Use `py` in place of `python3`, and backslashes in paths. For example:

  ```powershell
  py tools\openlcr.py ports
  py tools\openlcr.py inspect "$HOME\Downloads\openlcr.bin"
  py tools\openlcr.py flash "$HOME\Downloads\openlcr.bin" --dry-run
  py tools\openlcr.py flash "$HOME\Downloads\openlcr.bin" ^
      --port COM3 --confirm-test-device
  ```

- The tester appears as a `COM` port such as `COM3` (or `COM10` and higher).
  If `ports` finds nothing, install the WCH **CH341SER** driver.
- The GUI is also available on Windows as `py tools\flasher_gui.py` (or the
  standalone release executable when attached to a release).
- `make` is usually unavailable. Use:

  ```powershell
  py tools\openlcr.py build
  py -B -m unittest discover -s tests -v
  ```

- To build on Windows, install LLVM. The builder checks `PATH` and
  `C:\Program Files\LLVM\bin`, or set `OPENLCR_CLANG` and `OPENLCR_LLD` to the
  full `clang.exe` and `ld.lld.exe` paths.
- Different LLVM versions can produce different images. Use the same toolchain
  and pinned build date as a release when byte-identical output is required.

## Using the tester

The two main buttons are **TEST** and **MODE/ZENER**. The side switch selects
component mode (low) or IR mode (high).

| Task | What to do |
| --- | --- |
| Measure a component | Insert it in a socket and short-press **TEST**. |
| Zener Diode mode | In idle, short-press **MODE/ZENER** to toggle Zener mode, then press **TEST** to measure `Vz`. |
| Open Tools | Hold **MODE/ZENER** for about 1 second while idle. |
| Move in menus | **ZENER/MODE** selects the next item; hold it to scroll. **TEST** = OK / open / toggle. |
| Back / exit | **Long TEST** backs out one level; on the Tools list it returns home; at home it powers off. |
| Manual modes | **Tools → Measurements** opens Continuity, Live R, DHT, or Potentiometer. **TEST** toggles Hold/Resume; **long MODE/ZENER** opens Tools and stops the function. |
| IR mode | Flip the side switch to IR. Short **MODE/ZENER** cycles waveform → IR Info → IR History. Short **TEST** on IR History clears history. |

Tools includes **Measurements**, Threshold, Buzzer, Auto-off, **Calibration**,
**Diagnostics**, **PC Mode**, **Restore defaults**, and **About**.

## PC Mode (optional USB companion link)

PC Mode is an explicit mode entered from **Tools → PC Mode**. It is never
automatic, and standalone serial is silent. Normal standalone use does not
need PC Mode.

1. On the tester, open **Tools** (hold **ZENER/MODE**), move to **PC Mode**, and
   press **TEST**. The LCD shows the framed `PC Mode` screen.
2. Use [OpenLCR Companion](https://github.com/lefterisgar/openlcr-companion)
   or another host implementing the compact binary v1 protocol in
   [docs/protocols/usb-companion.md](docs/protocols/usb-companion.md). Open
   the CH341 serial port at **115200 8N1**, start with `HELLO`, and verify the
   `OLCR` magic.
3. The host can request component/Zener acquisitions, manual/DHT/Pot values,
   IR snapshots/history, diagnostics, calibration read, settings read/write,
   and bounded raw engine chunks.
4. Leave PC Mode with `SESSION_END`, or hold **TEST** for about 1.5 seconds.
   Long TEST returns to standalone idle instead of powering off.

While PC Mode is active, buttons other than long TEST are ignored; normal
button-press feedback still follows the Buzzer setting. LCD updates and
result/IR/manual beeps are suppressed, auto-off is paused, and low-battery
supervision is disabled because the tester is USB-powered. USART1, its RX
ring, and the PA9/PA10 pin mux are enabled only in PC Mode and shut down on
exit.

The PC-side host implementation lives in the separate
[OpenLCR Companion](https://github.com/lefterisgar/openlcr-companion)
repository, a desktop application built on this protocol. The wire contract is
documented in the [protocol guide](docs/protocols/usb-companion.md).

## Recover or restore stock firmware

The bundled `APP_LCR-P1-EN_V1.2.0_261111.bin` is the unmodified FNIRSI v1.2.0
update image, kept as the stock recovery image. Put the tester into upgrade
mode as described above, then run:

```bash
python3 tools/openlcr.py flash APP_LCR-P1-EN_V1.2.0_261111.bin \
    --port /dev/ttyUSB0 --confirm-test-device
```

Read [docs/recovery.md](docs/recovery.md) first for the full recovery
walkthrough, permission help, calibration behavior, and recovery limitations.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/c/` | C11 firmware sources: `include/` and `src/` for `board/`, `measure/`, `storage/`, `ui/`, `ir/`, `pc/` and `system/`, plus the linker script. English UI strings are centralized in `include/ui/ui_strings.h`. |
| `firmware/README.md` | Firmware developer guide: layout, configuration, runtime and safety rules. |
| `tools/openlcr.py` | Unified CLI: `build`, `inspect`, `package`, `ports`, `gui`, `flash`. |
| `tools/flasher_gui.py` | Lightweight Tkinter flasher GUI sharing the CLI validation and transfer code. |
| `tools/build_flasher_gui.py` | PyInstaller build helper for standalone Linux/Windows flasher executables. |
| `tools/builder.py` | Clang + LLD firmware builder backend. |
| `tools/flasher.py` | Image validation, FNIRSI updater framing, carrier packaging and USB transfer. |
| `tools/win32serial.py` | Windows COM-port discovery and serial transport (standard-library `ctypes`). |
| `tools/pc_mode_hw_test.py` | Optional hardware regression script for PC Mode. |
| `tools/README.md` | Tooling guide and flashing walkthrough. |
| `Makefile` | Shortcuts: `build`, `package`, `test`, `clean`. |
| `docs/` | Firmware, hardware, protocol and project documentation. |
| `docs/README.md` | Documentation index by topic. |
| `docs/releases/` | Versioned release notes rendered on GitHub Releases. |
| `tests/` | Host logic, PC-link, build reproducibility, updater, packaging and docs tests. |
| `artifacts/` | Generated build output (git-ignored). |
| `APP_LCR-P1-EN_V1.2.0_261111.bin` | Official FNIRSI stock v1.2.0 image used as carrier baseline and recovery image. |

## Development and documentation

See [docs/development.md](docs/development.md) for the change loop, build
constraints, release steps, and commit guidelines.

- [Documentation index](docs/README.md) — all guides by topic
- [Recovery and calibration safety](docs/recovery.md) — flashing, first boot, stock restore
- [Firmware developer guide](firmware/README.md) — architecture, configuration and runtime
- [Tooling guide](tools/README.md) — CLI reference and troubleshooting
- [PC-link protocol](docs/protocols/usb-companion.md) — binary wire contract
- [OpenLCR Companion](https://github.com/lefterisgar/openlcr-companion) — desktop PC companion implementing PC-link v1

## Stock firmware sample and license

`APP_LCR-P1-EN_V1.2.0_261111.bin` is the official FNIRSI LCR-P1 v1.2.0 update
image, included unchanged as the carrier baseline and recovery image. It
remains vendor firmware. OpenLCR-P1 itself is available under the
[MIT License](LICENSE).

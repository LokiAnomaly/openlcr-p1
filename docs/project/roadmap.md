# Roadmap

## Current state: OpenLCR v0.17.0

- **Single standard profile:** 57,336 B raw, reset `0x0800DDB1`, SHA-256
  `7c2d69f8fc2bf623b808dcb360b0e2f05c79737097035964069a3e936d178d7e`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 21 2026"`); carrier 59,324 B
  SHA-256 `17928c5649eb5acf011cbc45a4545c235c2bb6acb24ae69cc7fdc9c7476962f2`,
  116 packets with the final persistence page erased. 1,544 B remain free
  below the persistence page; `.bss` is 1,680 B.
- **Persistence:** calibration and settings share one 48-byte CRC-32 record
  on the final flash page `0x0800FE00–0x08010000`; the application occupies
  `0x08001800–0x0800FE00`.
- **Tooling:** `tools/openlcr.py` unifies building, inspection, carrier
  packaging, port discovery and explicit-port transfers with confirmation. It
  validates OpenLCR image layout/vectors, writes the final persistence page as
  `0xFF` and does not pin OpenLCR firmware hashes; the stock baseline remains
  hash-pinned.
- **Tests:** host logic, build reproducibility, updater framing, packaging and
  measurement-parser tests (`make test`).
- **Highlights:** External battery voltage reading has been removed entirely
  (battery menu entry, ready/status screens, battery result renderer,
  class-9 fields/rendering and measurement helper), because even weak-pull
  probing left cells heating/sagging and the usable range was poor. Internal
  low-battery ADC supervision remains. Removed the unused `STR_OPEN_HINT`
  string and switched the English font to a 75-glyph subset with an
  ASCII index map (removed 20 unused glyphs). Removed the compile-time
  `OPENLCR_FEATURE_TEST_BEEP` and `OPENLCR_FEATURE_MENU` switches; beeps are
  controlled at runtime by Tools → Buzzer with `OPENLCR_DEFAULT_BUZZER_ON` as
  the config factory default, and the menu is always built. Cleaned duplicate
  code paths: shared ADC wait helper, hoisted probe selector tables, shared
  pin-offset probe helpers across measure/measure_extra, shared header helper,
  unified menu advance helper and pruned unused runtime memclr/memset helpers.
  Also included: original stock ZIF/pinout layout on non-Zener
  identification screens, Tools UI with Measurements submenu (left title,
  divider, page badge, y=22/15 rows, `TEST:OK ZENER:Next` hint, hold-ZENER
  continuous scroll, direct IR return when selecting a manual function with
  PC14 high), Zener idle
  `Vz: --` + `TEST: Measure` and measured result, aligned Pot Info/main `OPEN`
  prompt via shared helper with no identical redraws, DHT/Pot Info pages,
  IR History TEST reset, auto-off hold protection,
  two-sample low-battery filtering, calibration timing validation,
  Continuity/Live-R/Potentiometer modes, locked pot mapping/WEAR/WIPER/OPEN
  diagnostics, shared headers, press/menu-repeat beeps, hierarchical long-TEST
  back, manual-mode Zener suppression, Pot Info/main Pot partial-glyph refresh
  and shifted `Mis:`/`Err:` fields. Probe,
  calibration, ADC and board modules build with `-Oz`.

## Deferred standalone features

- Forced component-class Test modes (Auto/Resistor/Capacitor/Transistor/Diode
  etc.).
- Semiconductor curve tracer and capacitor discharge graphs.
- Potentiometer linear/log taper auto-recognition (needs mechanical angle or
  controlled-rotation reference).
- Extra languages and non-ASCII glyphs.
- Further IR protocols/RC6 modes, 433 MHz support.
- Auto-scan multi-pass averaging.
- Bench verification of the current manual/potentiometer/DHT/display-cache changes.
- External battery voltage reading is intentionally unsupported (removed after
  safety audit).

## Future: UART telemetry and Linux companion

The normal-mode USART1 link is now hardware-verified (PA9 TX and PA10 RX,
115200 8N1, 16 KiB full-duplex echo at 11.33 KB/s). The v1 design contract is
compact binary framing with device-side acquisition and PC-side formatting,
documented in [usb-companion.md](../protocols/usb-companion.md). UART remains
compiled out of the default standalone build until the PC-mode shell and
protocol are implemented.

Recommended repository split:

- **UART support:** add it to this firmware repo behind a compile-time feature
  flag (for example `OPENLCR_FEATURE_SERIAL_TX` / `OPENLCR_FEATURE_COMPANION`)
  in `config.h`, keeping the default standalone image silent and preserving its
  byte-identical build. A separate firmware fork is unnecessary until the
  protocol or hardware constraints diverge substantially.
- **PC companion:** develop the Linux CLI/GUI in a separate repository once
  the binary protocol contract and host codec are ready. Keep the small
  protocol fixtures/parser in this repo as the contract, and have the companion
  depend on or vendor them. A monorepo is reasonable later if firmware and GUI
  share frequent API changes, but the standalone tester and updater have
  different release cadences.

## Recovery and hardware verification gates

- Automated flash read-back, a formal known-reference stock baseline and
  interrupted-transfer behavior remain open verification items.
- Recovery relies on the stock updater workflow; see
  [recovery.md](../recovery.md).
- MCU package/revision, probe resistor values and board-level pin continuity
  require a matching spare or manufacturer evidence.

# Roadmap

## Current state: OpenLCR v0.14.0

- **Single standard profile:** 58,641 B raw, reset `0x0800E199`, SHA-256
  `598ca092967cf4845bb10ee9dbe52977d8077c7546773984092bb25e58fec997`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 21 2026"`); carrier 59,324 B
  SHA-256 `05fc81b04a2bb8bf2e85d4e49c8c38f93d0f3ad9116c0f00b0ce382031308679`,
  116 packets with the final persistence page erased. 239 B remain free
  below the persistence page; `.bss` is 1,688 B.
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
- **Highlights:** responsive manual Continuity/Live-R/Potentiometer modes with
  bounded per-pair resistance measurement, locked potentiometer terminal
  mapping with smoothed readings, position bar and WEAR/WIPER/OPEN diagnostics,
  compile-time Zener/manual averaging parameters, consistent auto-off presets,
  consolidated Extras menu page, shared title/divider headers across result,
  manual, IR, DHT and menu screens, TEST cancellation through scan/dispatch/
  Zener measurements, press/menu-repeat beeps, hierarchical long-TEST back in
  menus, manual-mode Zener suppression, more proportional DHT icon with static
  units/labels and value-only updates, DHT strong-pull-up retry, IR Info/NEC
  fixes, and `-Oz` UI sizing.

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

## Future: UART telemetry and Linux companion

The proposed serial protocol (`OpenLCR/1` JSON lines) and Python capture parser
are documented in [usb-companion.md](../protocols/usb-companion.md). UART remains compiled
out of the default standalone build.

Recommended repository split:

- **UART support:** add it to this firmware repo behind a compile-time feature
  flag (for example `OPENLCR_FEATURE_SERIAL_TX` / `OPENLCR_FEATURE_COMPANION`)
  in `config.h`, keeping the default standalone image silent and preserving its
  byte-identical build. A separate firmware fork is unnecessary until the
  protocol or hardware constraints diverge substantially.
- **PC companion:** develop the Linux CLI/GUI in a separate repository once
  the record format is stable. Keep the small parser/protocol fixtures in this
  repo as the contract, and have the companion depend on or vendor them. A
  monorepo is reasonable later if firmware and GUI share frequent API changes,
  but the standalone tester and updater have different release cadences.

## Recovery and hardware verification gates

- Automated flash read-back, a formal known-reference stock baseline and
  interrupted-transfer behavior remain open verification items.
- Recovery relies on the stock updater workflow; see
  [recovery.md](../recovery.md).
- MCU package/revision, probe resistor values and board-level pin continuity
  require a matching spare or manufacturer evidence.

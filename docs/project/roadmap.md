# Roadmap

## Current state: OpenLCR v0.16.2

- **Single standard profile:** 58,845 B raw, reset `0x0800E2D5`, SHA-256
  `f6cc1d4b26b95899fab699d701219c1096a5e5ad2c7caf5c4782f4fb85e220d9`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 21 2026"`); carrier 59,324 B
  SHA-256 `a939a0745b631002e9c4f068d2cd656ec147704672dd78d519e0690106a27078`,
  116 packets with the final persistence page erased. 35 B remain free
  below the persistence page; `.bss` is 1,696 B.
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
- **Highlights:** Extras → Battery now uses a safe high-impedance weak-pull
  measurement: ready screen keeps probes floating/PB3 low, then TEST uses only
  ~40 kOhm internal pull-downs/pull-up (no push-pull drive and no 500-sample
  sink window), preventing sparks, sag and battery heating; automatic scans
  keep fast probe discharge and calibration keeps the full probe check.
  Original stock ZIF/pinout layout restored on initial/idle/unknown/measuring
  screens (original warning/panel/key positions) with the shared header and
  divider retained. Tools and Extras now share a common UI (left title,
  divider, page badge, y=22/15 px rows, `TEST:OK ZENER:Next` hint) with
  hold-ZENER continuous scrolling in both lists; selecting an Extras entry
  while PC14 is in IR position returns directly to IR without flashing the
  extra. Zener idle intentionally shows `Vz: --` + `TEST: Measure` until
  TEST; result shows measured `Vz:`. Pot Info `OPEN`/prompt uses the same
  y=84 position and shared helper as the main Pot screen with no identical
  redraws. Probe, calibration, ADC and board modules now build `-Oz`.
  Earlier features retained: DHT/Pot Info pages, automatic IR History TEST
  reset, auto-off hold protection, cancellation beep, two-sample low-battery
  filtering, calibration timing validation, Continuity/Live-R/Potentiometer
  modes, locked pot mapping/WEAR/WIPER/OPEN diagnostics, shared headers,
  press/menu-repeat beeps, hierarchical long-TEST back, manual-mode Zener
  suppression, DHT strong-pull-up retry, Pot Info/main Pot partial-glyph
  refresh and shifted `Mis:`/`Err:` fields.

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

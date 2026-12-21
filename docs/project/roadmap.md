# Roadmap

## Current state: OpenLCR v0.16.1

- **Single standard profile:** 58,725 B raw, reset `0x0800E265`, SHA-256
  `9cfdc94382b345ee19da9bec20ec8ef936c43b0369feb4b0083f23d3568a3143`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 21 2026"`); carrier 59,324 B
  SHA-256 `6ce96dadf4b2738f01b4572f6d1d9865ef5cbe6ec4b90061a4a14678779dd8c9`,
  116 packets with the final persistence page erased. 155 B remain free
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
- **Highlights:** Extras → Battery now opens a safe high-Z ready screen
  (connect-first prompt, probes released) and only TEST starts a brief bounded
  4-iteration measurement with cancelable status and dedicated battery
  rendering (no generic component dispatch or capacitor/diode spillover);
  automatic scans keep the fast probe release, calibration keeps the full
  500-sample probe check, and no battery window runs in normal scans.
  Restored and polished the stock ZIF/pinout initial/idle/unknown backdrop;
  Zener mode shows `Vz: --` + `TEST: Measure` on idle and always renders the
  measured `Vz:` on result in its dedicated clean layout; DHT/Pot Info pages
  retained and redundant Continuity/Live-R Info pages removed; IR History TEST
  reset, auto-off hold protection, cancellation beep, two-sample low-battery
  filtering and calibration timing validation retained. Probe and calibration
  modules now build `-Oz`, keeping size below v0.16.0. Earlier work retained:
  responsive Continuity/Live-R/Potentiometer modes, locked pot mapping with
  WEAR/WIPER/OPEN diagnostics, consolidated Extras menu, shared title/divider
  headers, cooperative TEST cancellation, press/menu-repeat beeps,
  hierarchical long-TEST back, manual-mode Zener suppression, DHT strong-pull-
  up retry/value-only updates (with external pull-up caveat), Pot Info/main
  Pot partial-glyph value refresh (units/`%` untouched when length is
  unchanged, `Mis:`/`Err:` shifted left for two-digit values).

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

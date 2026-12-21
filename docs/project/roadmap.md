# Roadmap

## Current state: OpenLCR v0.16.0

- **Single standard profile:** 58,813 B raw, reset `0x0800E2F1`, SHA-256
  `32a6b79bb16db424c5c9f4d5d2049ee6412f602bfda1d8cbcf28fb3dba5b72ce`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 21 2026"`); carrier 59,324 B
  SHA-256 `d6b45fd8c746b34337f233a2a30307f352423db53b3236b6c2437b9d56999866`,
  116 packets with the final persistence page erased. 67 B remain free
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
- **Highlights:** Extras now hosts one-shot Battery measurement (status and
  cancellation, result via the battery renderer) while automatic scans use
  the fast probe release and no longer run the slow external-battery window;
  Zener UI renamed to `Zener Diode`/`Vz:` with full cleared/idle/measuring/
  result redraws, always-rendered voltage and no stock pinout backdrop;
  every manual mode (including Continuity/Live R) toggles a secondary Info
  page; IR History TEST resets IR info/history memory; auto-off is held while
  TEST/MODE is down; cancellation plays a short beep; low-battery detection
  requires two consecutive low samples; calibration validates timing bytes on
  record load. Earlier work retained: responsive Continuity/Live-R/
  Potentiometer modes, locked pot mapping with WEAR/WIPER/OPEN diagnostics,
  consolidated Extras menu, shared title/divider headers, cooperative TEST
  cancellation, press/menu-repeat beeps, hierarchical long-TEST back,
  manual-mode Zener suppression, DHT strong-pull-up retry/value-only updates
  (with external pull-up caveat), Pot Info/main Pot partial-glyph value
  refresh (units/`%` left untouched when field length is unchanged, `Mis:`/
  `Err:` shifted left for two-digit values) and `-Oz` UI sizing.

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

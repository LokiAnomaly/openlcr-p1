# Roadmap

## Current state: OpenLCR v0.12.0 / build v29

- **Single standard profile:** 57,775 B raw, reset `0x0800DED1`, SHA-256
  `a1cb5dcd3f7eb0f8459494b43d2c7c9d6c6b1fbeb72ad3789d738d0c18e19339`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 20 2026"`); carrier 59,324 B
  SHA-256 `de5b3ad72e38a971ae3727ddbf9809f6bf538b95a594b692e17dbebf04ffee21`,
  116 packets with the final persistence page erased. 1,105 B remain free
  below the persistence page; `.bss` is 1,640 B.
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
  fast bounded per-pair resistance measurement, locked potentiometer terminal
  mapping with smoothed readings, position bar and WEAR/WIPER/OPEN diagnostics,
  Pot Info and DHT Info pages, a dedicated Modules menu page, DHT strong-pull-up
  retry, IR Info/NEC fixes, cached/partial LCD redraws across result, IR,
  manual and menu screens, and `-Oz` UI sizing.

## Deferred standalone features

- Forced component-class Test modes (Auto/Resistor/Capacitor/Transistor/Diode
  etc.).
- Semiconductor curve tracer and capacitor discharge graphs.
- Potentiometer linear/log taper auto-recognition (needs mechanical angle or
  controlled-rotation reference).
- Extra languages and non-ASCII glyphs.
- Further IR protocols/RC6 modes, 433 MHz support.
- Auto-scan multi-pass averaging.
- Bench verification of the v29 manual/DHT/display-cache changes.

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

# Roadmap

## Current state: OpenLCR v0.12.0 / build v29

- **Single standard profile:** 57,999 B raw, reset `0x0800DF55`, SHA-256
  `f2f3cf77d612aa921b15ae9d41ceb055aa0cf5d8f37992eff9ee2eeff5d622b1`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 20 2026"`); carrier 59,324 B
  SHA-256 `f1efabd5c28596f92e07579e3b1ca1937bf9b872ae87fd9044c1a79dbcfecc6f`,
  116 packets with the protected final packet matching stock. 369 B remain
  free below the safe persistence page; `.bss` is 1,640 B.
- **Persistence:** calibration and settings live on the safe page
  `0x0800FC00`; the protected stock calibration page
  `0x0800FE00–0x08010000` is never erased or programmed.
- **Tooling:** `firmware/flash.py` validates image layout/vectors, preserves
  the protected final packet and performs explicit-port transfers with
  confirmation; it does not pin firmware hashes.
- **Tests:** host logic, build reproducibility, updater framing, packaging and
  measurement-parser tests (`make test`).
- **Highlights:** responsive manual Continuity/Live-R/Potentiometer modes with
  fast bounded per-pair resistance measurement, Pot Info and DHT Info pages, a
  dedicated Sensors menu page, DHT strong-pull-up retry, IR Info/NEC fixes,
  cached/partial LCD redraws across result, IR, manual and menu screens, and
  `-Oz` UI sizing.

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
are documented in [usb-companion.md](usb-companion.md). UART remains compiled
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
  [recovery.md](recovery.md).
- MCU package/revision, probe resistor values and board-level pin continuity
  require a matching spare or manufacturer evidence.

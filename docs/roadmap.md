# Roadmap

## Current state: OpenLCR v0.12.0 / build v29

- **Standard build:** 58,222 B raw, reset `0x0800E0CD`, SHA-256
  `d366076c97fc15290e2d4cdb258076090e63106caa78865ba60731f9532800e5`;
  carrier 59,324 B SHA-256
  `3890d9563f83568661365342befacd05943799126732de72224cb439283120be`,
  116 packets with the protected final packet matching stock.
- **Experimental full-flash build:** 56,906 B raw, SHA-256
  `8871397808db452ae5a53cbe7d582cf32a108b655b32bd8cc8856d8e8ec4f86c`,
  persistence compiled out. This is the current tester image.
- **Tests:** host logic, build reproducibility, updater framing, packaging and
  measurement-parser tests (`make test`).
- **Highlights:** responsive manual Continuity/Live-R/Potentiometer modes with
  fast bounded per-pair resistance measurement, Pot Info and DHT Info pages, a
  dedicated Sensors menu page, DHT strong-pull-up retry, IR Info/NEC fixes and
  `-Oz` UI sizing.

## Next: full-flash persistence redesign (planned, not implemented)

Replace the temporary persistence-disabled full-flash build with one clean
layout that reclaims the old safe page for code and uses a single OpenLCR
persistence page:

- **Application:** `0x08001800–0x0800FE00` = 58,880 B (`lcrp1_full.ld` FLASH
  length `0xE600`, build guard `0x0800FE00`).
- **Persistence:** `0x0800FE00–0x08010000` = 512 B, owned entirely by OpenLCR.
  The stock record at `0x0800FFD0` is never read or treated as stock.
- **Record:** 48 bytes at page start — magic `u32`, version `u32 = 1`,
  payload length `u32 = 32`, 16-byte calibration payload, 8-byte settings
  payload, 8 reserved zero bytes, CRC-32 over the first 44 bytes; rest of the
  page `0xFF`.
- **Packaging/transfer:** `hello` + `0xFF` padding to `0xE600` (115 full
  blocks) + one final all-`0xFF` block with the end marker = 116 packets; no
  stock bytes copied. Reflashing resets the persistence page; first boot runs
  defaults/calibration once.
- **Compatibility:** standard-build code paths remain preprocessed and
  byte-identical via `#if OPENLCR_FULL_FLASH` branches only.
- Expected free application space: about 650 B (~512 B gain over standard).

## Deferred standalone features

- Forced component-class Test modes (Auto/Resistor/Capacitor/Transistor/Diode
  etc.).
- Semiconductor curve tracer and capacitor discharge graphs.
- Potentiometer linear/log taper auto-recognition (needs mechanical angle or
  controlled-rotation reference).
- Extra languages and non-ASCII glyphs.
- Further IR protocols/RC6 modes, 433 MHz support.
- Auto-scan multi-pass averaging.
- Bench verification of the v29 manual/DHT changes.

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
- Sealed-unit recovery relies on the stock updater workflow; see
  [recovery.md](recovery.md).
- MCU package/revision, probe resistor values and board-level pin continuity
  require a matching spare or manufacturer evidence.

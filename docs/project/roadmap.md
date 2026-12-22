# Roadmap

## Current state: OpenLCR v0.17.0

- **Single standard profile:** 58,816 B raw, reset `0x0800E2A1`, SHA-256
  `583d0d6332fd502eb55fc14070c609c1302a47f66b1861ce3537078728786b87`
  (reproducible with `OPENLCR_BUILD_DATE="Dec 22 2026"`); carrier 59,324 B,
  SHA-256 `2f540e41ed58ce9d3d577748a359f421acde5c065da93948393fb91f2ef24edc`,
  116 packets with the final persistence page erased. 64 B remain free below
  the persistence page; `.bss` is 1,944 B.
- **Persistence:** calibration and settings share one 48-byte CRC-32 record
  on the final flash page `0x0800FE00–0x08010000`; the application occupies
  `0x08001800–0x0800FE00`. Every reflash erases the persistence page, so
  first boot runs open-socket calibration.
- **Tooling:** `tools/openlcr.py` unifies building, inspection, carrier
  packaging, port discovery and explicit-port transfers with confirmation. It
  validates OpenLCR image layout/vectors, writes the final persistence page as
  `0xFF` and does not pin OpenLCR firmware hashes; the stock baseline remains
  hash-pinned.
- **Tests:** host logic, build reproducibility, updater framing, packaging,
  frame codec/parser tests, documentation checks and measurement-parser tests
  (`make test`). The PC-link v1 baseline was also exercised on hardware:
  216 serial checks plus SESSION_END and long-TEST exit, with relay/socket
  scans running on open sockets.
- **PC Mode (implemented):** explicit **Tools -> PC Mode** screen and dedicated
  main-loop branch. It suppresses LCD/result beeps and button beeps, locks
  buttons except long TEST, pauses auto-off, skips low-battery supervision,
  reuses component/Zener acquisition without rendering, services manual/DHT/Pot
  and IR state without display output, and exits to standalone idle on
  `SESSION_END` or long TEST. USART1, its PA9/PA10 pin mux and the IRQ28 RX ring
  are opened only while PC Mode is active and shut down on exit.
- **PC-link v1 protocol (implemented and hardware-tested):** compact
  little-endian framing with CRC-8/ATM, 64-byte payload bound, handshake/
  capabilities, status/diagnostics/calibration read, settings read/write,
  function control and compact latched results for all engine result kinds,
  manual/DHT/Pot getters and hold, IR get/history/reset and bounded raw
  `g_measure` chunks. Contract and hardware notes are in
  [usb-companion.md](../protocols/usb-companion.md).
- **Highlights of the standalone firmware:** stock-style automatic
  measurement, Zener Diode mode, transient manual Continuity/Live-R/
  Potentiometer/DHT modes, multi-protocol IR with duplicate suppression,
  Tools menu with Measurements submenu, runtime Buzzer/Auto-off/continuity
  threshold settings, internal low-battery supervision (external battery
  voltage reading intentionally removed), and shared result/manual/menu UI.
  Removed unused strings/glyphs and compile-time test/menu switches; shared
  ADC/probe/render/menu helpers and split measurement acquire/render paths.
  UI, logic, board, ADC and LCD modules use `-Oz`; timing-sensitive capture
  drivers stay `-Os`.

## Deferred standalone features

- Forced component-class Test modes (Auto/Resistor/Capacitor/Transistor/Diode
  etc.).
- Semiconductor curve tracer and capacitor discharge graphs.
- Potentiometer linear/log taper auto-recognition (needs mechanical angle or
  controlled-rotation reference).
- Extra languages and non-ASCII glyphs.
- Further IR protocols/RC6 modes, 433 MHz support.
- Auto-scan multi-pass averaging.
- Bench accuracy verification with known components, DHT sensors, IR remotes
  and potentiometer fixtures.
- External battery voltage reading is intentionally unsupported (removed after
  safety audit).

## Future: PC companion host application

The firmware side of the v1 protocol is complete and hardware-tested. A
separate Linux CLI/GUI companion application is not included in this
repository; it can be developed against
[usb-companion.md](../protocols/usb-companion.md) and the host codec fixtures.
Reserved protocol growth points stay opt-in/append-only: `RAW_IR`/
`RAW_CAPTURE` chunk regions, device event subscriptions (`0xF0..0xFF`) and
any new capabilities/result kinds. Normal standalone serial carries no
protocol and remains silent.

## Recovery and hardware verification gates

- Automated flash read-back, a formal known-reference stock baseline and
  interrupted-transfer behavior remain open verification items.
- Recovery relies on the stock updater workflow; see
  [recovery.md](../recovery.md).
- MCU package/revision, probe resistor values and board-level pin continuity
  require a matching spare or manufacturer evidence.
- Absolute analog measurement accuracy/calibration reference units remain
  hardware-characterization questions.

# Firmware developer guide

This directory contains the OpenLCR-P1 C11 firmware sources and linker script.
The active firmware lives under [c/](c/) (OpenLCR v0.17.0). The
builder, packager and flasher live in [../tools/](../tools/) and are documented
in [tools/README.md](../tools/README.md).

## Layout

| Path | Purpose |
| --- | --- |
| `c/include/config.h` | Firmware version (`0.17.0`), `__DATE__`-based build date, language selection, compile-time feature switches (`PC_LINK`, `SERIAL_DIAG`) and factory defaults. |
| `c/include/board/` | N32G032 register/board headers, ADC, inputs, LCD, probe and timing interfaces. |
| `c/include/measure/` | Measurement, calibration, inductance tables, manual modes and DHT interfaces. |
| `c/include/storage/` | Settings and flash persistence interfaces. |
| `c/include/ui/` | String IDs/i18n, menu and UI asset interfaces. |
| `c/include/ir/` | IR capture, IR protocol decode and NEC interfaces. |
| `c/include/pc/` | Compact PC-link codec and PC Mode handler interfaces. |
| `c/include/system/` | Freestanding math/runtime interfaces. |
| `c/src/main.c` | Boot sequence, calibration gate, main loop and state-machine routing. |
| `c/src/board/` | Board/clock/power, inputs, ADC, probe, timing and ST7735 LCD drivers. |
| `c/src/measure/` | Measurement engine, calibration, inductance tables, manual modes and DHT11/DHT22. |
| `c/src/storage/` | Settings validation and final-page flash persistence. |
| `c/src/ui/` | i18n lookup, UI assets/fonts, renderers and Tools menu. |
| `c/src/ir/` | IR capture, multi-protocol decode and NEC decoder. |
| `c/src/pc/` | Bounded frame codec and PC Mode v1 command handlers. |
| `c/src/system/` | Vector table/reset startup, freestanding ABI runtime and integer math. |
| `c/lang/lang_en.inc` | Data-only English string table. |
| `c/lcrp1.ld` | Standard Cortex-M0 linker script; hard guard below the persistence page. |
| `../tools/builder.py` | Clang + LLD build backend (no libc/libgcc). `build(directory, build_date=None)` can pin `OPENLCR_BUILD_DATE` for release tests. Sources are discovered recursively and sorted by basename so folder moves do not alter link order or the byte-identical image. |
| `../tools/flasher.py` | Image validation, update framing, carrier packaging and serial transfer. |
| `../tools/openlcr.py` | Unified CLI: `build`, `inspect`, `package`, `ports`, `flash`. |

## Building and testing

See the [development workflow](../docs/development.md) for the day-to-day
change loop, build constraints and release checklist.

```bash
make test                 # host logic + build + updater + parser tests
make build                # builds artifacts/openlcr.bin (standard build)
make package              # builds artifacts/openlcr-usb.bin

python3 tools/openlcr.py inspect artifacts/openlcr.bin
python3 tools/openlcr.py package artifacts/openlcr.bin \
    --output artifacts/openlcr-usb.bin
```

The build uses Clang (Xilinx Vivado 2025.2 Clang 16 auto-detected, or
`OPENLCR_CLANG`) and `ld.lld` (`OPENLCR_LLD`). The image links at
`0x08001800`; the linker and `tools/openlcr.py` reject any standard image
reaching the persistence page `0x0800FE00` or changing the vector-table
contract. Writable statics must be zero-initialized (`.bss` only); the linker
asserts that `.data` is empty because the raw binary has no separate RAM load
segment.

Current release artifact (reproducible with `OPENLCR_BUILD_DATE="Dec 22 2026"`):
raw `artifacts/openlcr.bin` is 58,816 bytes, reset `0x0800E2A1`, SHA-256
`583d0d6332fd502eb55fc14070c609c1302a47f66b1861ce3537078728786b87`;
carrier `artifacts/openlcr-usb.bin` is 59,324 bytes, SHA-256
`2f540e41ed58ce9d3d577748a359f421acde5c065da93948393fb91f2ef24edc`.
Usable app space is `58,880` bytes (`0x08001800–0x0800FE00`), leaving 64
bytes free before the persistence page; `.bss` is 1,944 bytes. Without a
pinned build date the `__DATE__` string changes the hash but not the layout or
size. Build options include `-fomit-frame-pointer`; timing-critical
acquisition/capture drivers stay at `-Os` while UI/logic and the
SysTick-delayed LCD use `-Oz`.

## Safety boundaries and persistent storage

- **Persistence:** calibration and settings live on the final 512-byte flash
  page `0x0800FE00–0x08010000`. One 48-byte CRC-32 protected record starts at
  `0x0800FE00`; the rest of the page stays erased (`0xFF`). The stock record at
  `0x0800FFD0` is not read.
- **Record layout:** at offset `0x00` magic `0x4F4C4350`, version `3`, payload
  length `32`; at `0x0C` the 16-byte calibration payload (ADC scale at `+12`
  and timed-path bytes); at `0x1C` the 8-byte settings payload `{buzzer_on,
  auto_off_code, continuity_code, 0, 0, 0, 0, 0}`; at `0x24` eight reserved
  zero bytes; at `0x2C` CRC-32 over the first 44 bytes. The page erases as a
  unit, so settings and calibration are always rewritten together and verified.
- **Settings compatibility:** the payload is fixed at 8 bytes. Manual functions
  are transient and never stored as settings.
- **Calibration validation:** ADC scale must be `3000..7000` and timing bytes
  must be `0` (default offsets) or `1..200`; implausible results are never
  persisted. On a fresh/invalid record failure falls back to defaults (scale
  `4940`, zero timing) and shows `Using defaults`; recalibrating a device with
  a valid record keeps the previous calibration and shows `Keeping previous`.
  Records with an invalid scale or timing bytes are rejected on load.
- **Calibration flow:** `run_calibration_flow()` resets measurement sample
  count to the stock default, raises PB3 and waits 20 ms before the open-probe
  check, holds PB3 through calibration and lowers it on skip/completion.
  Calibration runs at first boot or from Tools → Calibration → TEST
  recalibrate; TEST in IR mode does not start calibration. MODE skips.
- **PB3 / relay:** PB3 is the likely measurement relay/frontend control,
  driven low/config-output at the top of `lcr_init()`. Automatic measurements
  raise it for the active cycle; manual modes raise it once while active and
  release it on Hold/menu/mode change/low-battery/power-off.
- **`PF6`:** Zener boost enable is driven low at boot and outside Zener mode.
- **Transfer confirmation:** `tools/openlcr.py flash` accepts any structurally
  valid OpenLCR image, writes the final persistence page erased (`0xFF`),
  requires `--port` and `--confirm-test-device` and validates the CH341 bridge
  (`1a86:7523`). Never transfer firmware without fresh explicit confirmation
  and port selection. The v0.17.0 image and the PC-link v1 protocol were
  exercised on hardware (216 protocol checks plus long-TEST and SESSION_END
  exit paths); updater acknowledgement remains only the stock vendor rule.
- **USART1 / PC Mode:** `OPENLCR_FEATURE_PC_LINK` is default-on but USART1,
  the PA9/PA10 AF4/pull mux, the IRQ28 RX ring and interrupts are initialized
  only when entering **Tools -> PC Mode** and shut down (waiting for TX
  complete, disabling the RX IRQ and returning PA9/PA10 to inputs) on exit.
  Standalone serial remains silent (`OPENLCR_FEATURE_SERIAL_DIAG` stays off).
  USART1 PA9 TX/PA10 RX at 115200 8N1 are hardware-verified through the CH341
  bridge; the PC protocol is documented in
  [../docs/protocols/usb-companion.md](../docs/protocols/usb-companion.md).

## Configuration and localization

`c/include/config.h` centralizes `OPENLCR_VERSION`, `OPENLCR_BUILD_DATE`
(defaults to `__DATE__`; About converts it to ISO `yyyy-mm-dd`), `OPENLCR_LANG`
(one language per image, default English), `OPENLCR_FEATURE_PC_LINK`
(default-on explicit PC Mode), the optional `OPENLCR_FEATURE_SERIAL_DIAG`
stock diagnostic chatter switch (off), measurement compile-time parameters
(`OPENLCR_ZENER_SAMPLES`, `OPENLCR_MANUAL_AVG_CYCLES`) and factory defaults
including `OPENLCR_DEFAULT_BUZZER_ON` for the Tools → Buzzer setting. Every
visible label uses a `text_id_t` ID and `LCR_TR(id)`. The English build ships a
compact 75-glyph UI subset (`g_ui_font_index` maps printable ASCII to the
subset); languages that introduce additional ASCII characters must extend the
glyph table/index or use `UI_EXTRA_FONT_COUNT` for non-ASCII glyphs.

Each language is a single `c/lang/lang_xx.inc` file containing only designated
initializer entries for the `kStrings[STR_COUNT]` table declared in
`c/src/ui/i18n.c`; no functions, conditionals or helper code belong there. For
example:

```c
[STR_ABOUT_AUTHOR] = "Lefteris Garyfalakis",
```

`c/src/ui/i18n.c` selects the file with a compile-time `OPENLCR_LANG` check and
provides `i18n_text()`, `i18n_utf8_next()` and `i18n_text_cells()`. Strings are
UTF-8; non-ASCII glyphs are resolved through `ui_font_lookup()` in
`c/src/ui/ui_assets.c`.

To add a language:

1. Add `OPENLCR_LANG_xx` to `c/include/config.h`.
2. Copy `c/lang/lang_en.inc` to `c/lang/lang_xx.inc`, translate every entry,
   and keep each string to at most 21 cells (126 px at 6 px/cell).
3. Add a matching branch in `c/src/ui/i18n.c` that includes `lang_xx.inc`
   (unsupported selections are a compile-time `#error`).
4. If the language needs non-ASCII glyphs, provide a 12-row, 6-column extra
   glyph table via `UI_EXTRA_FONT_COUNT` / `g_ui_extra_font[]` and extend the
   host i18n test for the new table.

## Runtime overview

- **Boot:** settings defaults, board/clock/timers, inputs, ADC, read-only
  calibration load, settings load from the persistence record, splash (FNIRSI
  logo + centered `OpenLCR v0.17.0`), then open-socket calibration if no valid
  record.
- **Main loop:** TIM6-paced 5 ms ticks, 20 ms debounced button events, battery
  supervision (two consecutive low samples, then the 5 s low-battery
  countdown), configurable auto-off (30s / 60s / 120s / 300s / Off, applied
  consistently in every mode and reset while TEST or MODE is held), state
  machine `IDLE / BUSY_CHECK / MEASURE / ZENER_MEASURE / DISPATCH` plus the
  Tools menu, active manual mode service and explicit PC Mode. In PC Mode the
  loop suppresses LCD drawing/result beeps, locks buttons except long TEST,
  pauses auto-off, skips low-battery supervision entirely and services PC-link
  frames; SESSION_END or long TEST returns to standalone idle.
- **Inputs:** PC13 TEST, PF7 MODE/ZENER, PC14 transistor/IR switch. In
  component mode (PC14 low) short MODE toggles Zener mode; in IR mode (PC14
  high) short MODE cycles waveform -> IR Info -> IR History and never enables
  Zener (entering IR clears any active Zener/PF6). TEST short on IR History
  resets IR info/history memory and the cached last waveform (TEST is not a
  calibration trigger). Long MODE in idle or during a manual function opens
  Tools. Tools and the Measurements submenu use one menu style: the same
  left-aligned title + divider header, page badge, row start/spacing (y=22,
  step 15), selected-row inversion and bottom `TEST:OK ZENER:Next` hint. TEST
  short = OK/edit/open, ZENER short = next, long ZENER = continuous next while
  held (release/MODE_REL stops); long TEST backs out of Measurements or a
  detail page to the Tools list, while long TEST on the Tools list leaves to
  home (hold TEST again at home to power off). Detail hints remain
  `TEST:OK ZENER:Back`, `TEST:Recal ZENER:Back`, `TEST:Yes ZENER:No`. Flipping
  the PC14 switch while Tools is open saves and exits directly into that mode;
  selecting a manual function while PC14 is already high also exits straight
  to IR instead of briefly starting it. While a manual function is active,
  short MODE/ZENER never enters Zener mode: DHT and Potentiometer toggle
  their Info page, while Continuity/Live R ignore it (their main screen
  already shows the same value/threshold/status).
- **Buzzer:** PB8 uses AF5 (`TIM8_CH1`) via `GPIOB_AFRH`, with TIM8 `BDTR`
  MOE bit15 and `CR1` ARPE+CEN enabled. The Buzzer setting gates beeps on every
  debounced button press, each continuous menu-scroll repeat, confirm/result/
  IR-decode events, and the continuous continuity tone. Starting a test uses
  the press beep instead of a separate TEST-start tone.
- **Dispatch split:** `measure_dispatch_acquire()` runs the remaining
  acquisition/post-processing and stores `dispatch_kind` (plus diode Ir/cap
  arguments) in `g_measure`; `measure_dispatch_render()` only draws from that
  state. Standalone `state_dispatch()` calls both, while PC Mode calls acquire
  alone and latches the same result into a compact wire packet without LCD
  output.
- **Auto measurement:** six role permutations, classification paths, R/L and
  timing stages; pre-scan discharge/settle and a capacitor confirmation pass
  guard against residual-charge false classifications. Scans and timing use
  the fast probe discharge, which returns immediately once the sense nodes are
  already low and no longer runs the 500-sample external-voltage/battery
  window, so normal automatic detection is faster. Calibration still runs the
  full 500-sample probe check to reject external voltage while sockets are
  meant to be open; external battery voltage reading has been removed
  entirely (no menu measurement or class-9 result screen). TEST is ignored
  while a measurement is busy; the stages complete and release the frontend
  normally (the stock firmware has no mid-measurement cancellation path).
- **Zener Diode mode:** PF6 on, ADC channel 2 sampled/scaled with saturation;
  `OPENLCR_ZENER_SAMPLES` sets the ADC sample count (stock default 10). The
  dedicated `Zener Diode` screens fully clear and redraw: idle intentionally
  shows the `Vz: --` placeholder with `TEST: Measure` (no live sample runs
  until TEST; the title/symbol and placeholder confirm PF6/Zener mode is
  active), measuring shows `Measuring...`, and result replaces the placeholder
  with the measured voltage under `Vz:` even outside the stock valid band plus
  the reverse-insertion warning when the range flag is clear.
- **Manual functions (component mode, PC14 low):** Tools → Measurements
  lists Continuity, Live R, DHT and Potentiometer. TEST opens the selected
  function directly and exits the menu; there is no On/Off state and no
  persisted test mode. ZENER short steps through the list and long ZENER
  scrolls continuously; long TEST returns to Tools from Measurements and
  detail pages.
  While a manual function is active, short ZENER
  never enables Zener mode: DHT and Potentiometer toggle
  their Info page, while Continuity/Live R ignore it; long ZENER opens Tools
  and stops the function. Entering Tools from an active function stops it and
  returning home resumes normal Auto measurement.
  Continuity/Live R/Potentiometer use the bounded per-pair
  `measure_manual_resistance()` primitive with stock settling/sampling
  selectors (one pair per main loop tick, no full-scan timing) so readings
  match the automatic resistance path. Backdrops
  use stock-style green diagrams + colored numbered pads and value-only
  updates; static labels are drawn once per backdrop. Continuity displays
  resistance/threshold/`Continuity`/`OPEN` and sounds a continuous tone in
  range with Buzzer on.
  Potentiometer detects the wiper/end mapping from fresh raw pair readings
  only while the wiper is away from the extreme endpoints, requiring three
  consecutive consistent cycles before locking; the mapping then stays fixed
  for the rest of the function so pads and roles never flip near endpoints.
  Per-pair readings use light smoothing; brief misses are held, endpoint leg
  dropouts clamp to 0/100%, and lost wiper or total path reports `WIPER` or
  `OPEN`. Leg-sum mismatch above 20% is scored only after readings settle for
  several cycles (`WEAR`); sustained fault episodes are counted. The main
  screen draws a fixed schematic, a live incremental position bar, total
  resistance, wiper pin + position and colored track status; `Pot Info`
  (short ZENER) adds L/R legs, sweep span, mismatch % and fault count. Static
  LCD labels stay in place; only changed value fields repaint. The `OPEN` /
  `Turn wiper` prompt uses the same shared helper and y=84 position on both
  main and Pot Info screens, and identical prompts are not redrawn. Linear/log
  taper auto-recognition remains deferred (needs mechanical angle/controlled
  rotation reference). TEST short toggles Hold/Resume; Hold releases
  PB3/front-end and DHT power.
  `OPENLCR_MANUAL_AVG_CYCLES` sets the number of measurement blocks averaged
  for Continuity/Live R (default 1, fastest); potentiometer uses its own fixed
  smoothing for responsive tracking, and auto component scan stays single-pass.
- **DHT11/DHT22:** Tools → Measurements hosts the single `DHT` function. Entering or resuming DHT probes the six 3-pin VDD/DATA/GND
  permutations in order (`V-D-G`, `G-V-D`, `G-D-V`, `V-G-D`, `D-V-G`,
  `D-G-V`), locks the successful mode and renders a more compact white DHT22 /
  blue DHT11 icon with values.
  Only the number fields repaint; static `%` and `C` units and labels stay
  on the panel. Short ZENER toggles `DHT Info` (type, pins, raw 5-byte hex,
  checksum, frames/errors, last status); its labels are drawn once and only
  changed values are patched. TEST rechecks when absent. An external
  4.7k–10k DATA pull-up is recommended, wrong pinout candidates briefly bias
  the sensor through the frontend resistors, and pin current/voltage limits
  remain unverified.
- **IR mode:** PC14 high selects IR; TIM4/EXTI capture and multi-protocol
  decode (NEC, RC6 and others), waveform/Info screens, optional decode beep.
  Identical non-repeat frames within 150 ms are treated as one button press,
  suppressing duplicate beeps, frame counts and history entries.
- **Tools menu:** paged overlay with the Measurements submenu (Continuity,
  Live R, DHT, Potentiometer), Threshold, Buzzer, Auto-off, Calibration,
  Diagnostics, PC Mode, Restore defaults and About. Manual functions are opened
  directly from Measurements, not toggled On/Off. Calibration shows
  `Calibrated` or `Using defaults` status plus the recalculate action;
  Diagnostics shows the battery and numeric calibration values (Scale, T21,
  T20, T10). Settings save to the persistence page with CRC-32.
- **PC Mode:** Tools -> PC Mode draws the framed `PC Mode` screen, releases
  manual/IR/Zener activity and frontend pins, resets transient state, opens
  USART1 at 115200 8N1 (IRQ28 RX ring), and replaces the Tools list with the
  PC-link main-loop branch. Component/Zener start callbacks run synchronous
  acquisition and latch compact results; manual/DHT/Pot and IR continue to be
  serviced without LCD/beep output. `SESSION_END` sends OK first, then exits;
  long TEST also exits to standalone idle. The compact v1 protocol covers
  handshake/status, diagnostics, calibration read, settings read/write,
  function control/results, manual/DHT/Pot getters and hold, IR
  get/history/reset, and bounded raw `g_measure` chunks.
- **Display refresh:** result screens use the shared title + divider header
  and reuse their title/diagram, clearing only value rows when the
  component/role layout is unchanged; non-Zener identification/idle/unknown/
  measuring screens show the original stock ZIF/pinout layout (warning icon
  at its stock position, cyan panel and two rows of key boxes at the original
  x/y positions) under the shared header/divider, and redraw cleanly per
  status; Zener
  idle/measuring/result screens use their own dedicated cleared layout; IR
  result/info/history rows are patched only when changed;
  manual/Continuity/Potentiometer/DHT screens patch individual value rows;
  when a patched value keeps the same cell length only the changed glyph
  prefix is cleared/redrawn, so unchanged units/`%` glyphs (including Pot
  Info OHM and `%` suffixes) are not refreshed; the Pot Info `Mis:` and main
  Pot `Err:` fields sit one character left so two-digit values fit on-screen.
  DHT Info labels and DHT `%`/`C` units stay static. Menu list and
  Measurements navigation repaint only the affected rows (page changes
  repaint only the list area); Tools ↔ Measurements repaints only the
  title/badge/rows, keeping the divider and footer untouched; detail pages
  clear because their layout and hint change. Non-Zener
  identification/idle/measuring/unknown screens keep the shared warning
  image, ZIF socket panel and divider line and repaint only the title row.
  Full clears reset all caches.

## Deferred / not yet implemented

- Forced component-class Test modes, curve tracer/capacitor discharge graphs,
  potentiometer linear/log taper auto-recognition.
- Extra languages/glyphs, further IR protocols/RC6 modes, 433 MHz.
- A separate PC-side CLI/GUI companion application (the firmware protocol v1
  and contract in [../docs/protocols/usb-companion.md](../docs/protocols/usb-companion.md)
  are implemented and hardware-tested; reserved `RAW_IR`/`RAW_CAPTURE` streams
  and event subscriptions remain future work behind capability bits).
- Auto-scan multi-pass averaging and bench accuracy verification with known
  external components/DHT/remote/potentiometer fixtures.

See [../docs/firmware/architecture.md](../docs/firmware/architecture.md) for the module and
memory overview and [../docs/recovery.md](../docs/recovery.md) for flashing
safety.

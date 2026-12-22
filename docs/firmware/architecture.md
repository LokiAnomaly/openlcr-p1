# Firmware architecture

OpenLCR-P1 is a C11 replacement for the FNIRSI LCR-P1 stock
application. The active firmware lives in `firmware/c/` and is built as a
freestanding Cortex-M0 image linked at `0x08001800` with no libc/libgcc.

## Memory layout

Single standard profile (`lcrp1.ld`):

| Range | Size | Use |
| --- | ---: | --- |
| `0x08000000–0x08001800` | 6 KiB | Bootloader / pre-application space (not part of the update image). |
| `0x08001800–0x0800FE00` | 58,880 B | Application code, vectors, strings and assets. |
| `0x0800FE00–0x08010000` | 512 B | OpenLCR persistence page: one 48-byte calibration/settings record at `+0x00`, rest erased (`0xFF`). |

Writable statics must be zero-initialized (`.bss` only); the linker asserts
that `.data` is empty because the raw binary has no separate RAM load segment.
`tools/builder.py` enforces `BASE + len(image) <= 0x0800FE00`.

## Module layout

| Path | Responsibility |
| --- | --- |
| `include/config.h` | Version, `__DATE__`-based build date, language selection, compile-time feature switch and factory defaults. |
| `include/board/`, `src/board/` | N32G032 register map/board clocks, power, inputs, ADC, probe, timing and ST7735 LCD. |
| `include/measure/`, `src/measure/` | Stock-order measurement/classification, calibration, inductance tables, manual modes and DHT11/DHT22. |
| `include/storage/`, `src/storage/` | Settings validation and final-page flash persistence. |
| `include/ui/`, `src/ui/` | i18n string tables/UTF-8 helpers, UI assets/fonts, renderers and Tools menu. |
| `include/ir/`, `src/ir/` | PC14 IR switch, IR capture, multi-protocol decode, NEC decoder and IR Info screens. |
| `include/system/`, `src/system/` | Vector table/reset startup, freestanding ABI helpers and integer math. |
| `src/main.c` | Boot sequence, calibration gate, 5 ms tick loop, battery/auto-off, state machine and routing. |

Headers are included by basename across the domain folders;
`tools/builder.py` adds every include directory and discovers sources
recursively sorted by basename to keep link order deterministic. See
[firmware/README.md](../../firmware/README.md) for firmware details and
[tools/README.md](../../tools/README.md) for the build/package/flash workflow.

## Boot and main loop

1. Reset initializes MSP (`0x200018C8`), clocks and board peripherals, then
   loads settings and the calibration record read-only.
2. If no valid calibration record exists, the open-socket calibration wizard
   runs (PB3 bracketed, validation with defaults fallback).
3. The main loop runs on a 5 ms TIM6 tick with 20 ms debounced inputs,
   battery supervision (two consecutive low samples, then the 5 s low-battery
   countdown), configurable auto-off (30s / 60s / 120s / 300s / Off, applied
   in every mode and reset while TEST or MODE is held) and a state machine
   for idle, measurement, Zener measurement and dispatch.
4. Manual modes and the Tools menu are serviced cooperatively so TEST and
   MODE remain responsive; TEST is ignored while a measurement is busy and
   stages complete normally (stock has no mid-measurement cancellation path).
   Automatic scans use the fast probe discharge; calibration keeps the full
   500-sample external-voltage probe check to reject voltage on open sockets.
   External battery voltage reading is not implemented.

## Measurement dispatch

Classification and result presentation are separate steps:

- `measure_dispatch_acquire()` runs the remaining acquisition and
  post-processing (single-pair inductance timing, diode Ir/capacitance,
  MOSFET/IGBT gate timing, capacitor ESR/Vloss, BJT compensation) and stores a
  compact `dispatch_kind` plus the small diode `dispatch_arg0/1` results in
  `g_measure`.
- `measure_dispatch_render()` switches only on `dispatch_kind` and draws the
  matching LCD screen. It performs no acquisition and can be skipped entirely.
- `state_dispatch()` calls acquire then render for standalone operation. A
  future PC-link mode can call only `measure_dispatch_acquire()` and serialize
  the same state, so PC and LCD results cannot diverge. The PC-link contract
  is in [usb-companion.md](../protocols/usb-companion.md).

The split costs 96 B of flash and 8 B of `.bss` at present (render dispatch
shrank while the acquire switch was added) and keeps the shared decision in
one place for future serialization.

## Persistence

The final page `0x0800FE00` is erased as a unit and one 48-byte record is
rewritten and verified:

- **Header** at `0x00`: magic `0x4F4C4350`, version `3`, payload length `32`.
- **Calibration** at `0x0C`: 16-byte payload (ADC scale at `+12` and three
  timed-path bytes). Validation rejects implausible values; first-boot
  failure falls back to defaults, while recalibration failure keeps the
  previous valid calibration.
- **Settings** at `0x1C`: 8-byte payload `{buzzer_on, auto_off_code,
  continuity_code, 0, 0, 0, 0, 0}`. Manual functions are transient and not
  stored.
- **Reserved** at `0x24`: eight zero bytes.
- **CRC-32** at `0x2C`: computed over the first 44 bytes.

The USB updater carrier writes `0xFF` to the final page, so it is erased on
each reflash and calibration runs once on first boot.

## Input and UI model

- **PC13 TEST**, **PF7 MODE/ZENER**, **PC14** transistor/IR switch.
- In component mode (PC14 low), short MODE toggles Zener mode; in IR mode
  (PC14 high), short MODE cycles waveform/IR Info/IR History and Zener is never
  enabled. Short TEST on IR History resets IR info/history memory and the last
  decoded frame.
- Long MODE in idle or during a manual function opens Tools. Tools and the
  Measurements submenu use TEST short = OK/edit/open, ZENER short = next, long
  ZENER = continuous next while held; long TEST backs to the Tools list from
  Measurements or detail pages and exits to home from the Tools list. The
  Measurements submenu holds the transient manual functions (Continuity, Live
  R, DHT, Potentiometer); settings and actions follow on the Tools pages.
  Short MODE/ZENER toggles the Info page only for DHT and Potentiometer;
  Continuity/Live R ignore it. Short MODE/ZENER never enters Zener mode while
  a manual function is active. Selecting a manual-function entry while PC14
  is high exits straight to IR rather than flashing it first. Leaving Tools
  returns to normal Auto measurement without any persisted On/Off state.
- Result screens use the shared title + divider header. Result titles use
  component nouns (`Capacitor`, `Resistor`, `Dual Resistors`, `N-channel
  MOSFET`); quantity labels remain Capacitance/Resistance/Inductance.

## Build-time configuration

`firmware/c/include/config.h` centralizes `OPENLCR_VERSION`,
`OPENLCR_BUILD_DATE`, `OPENLCR_LANG` (one language per image), feature
switch (`SERIAL_DIAG`), measurement compile-time parameters
(`OPENLCR_ZENER_SAMPLES`, `OPENLCR_MANUAL_AVG_CYCLES`) and factory defaults
including `OPENLCR_DEFAULT_BUZZER_ON`. Translations live in data-only files
under `firmware/c/lang/`; visible strings use `text_id_t` IDs and `LCR_TR(id)`.
The English build uses a compact 75-glyph font subset with an ASCII index map.

See [firmware/README.md](../../firmware/README.md) for build commands, runtime
details and safety boundaries, and [roadmap.md](../project/roadmap.md) for deferred work.

# Firmware architecture

OpenLCR-P1 is a clean-room C11 replacement for the FNIRSI LCR-P1 stock
application. The active firmware lives in `firmware/c/` and is built as a
freestanding Cortex-M0 image linked at `0x08001800` with no libc/libgcc.

## Memory layout

### Standard profile (`lcrp1.ld`, default)

| Range | Size | Use |
| --- | ---: | --- |
| `0x08000000–0x08001800` | 6 KiB | Bootloader / pre-application space (not part of the update image). |
| `0x08001800–0x0800FC00` | 58,368 B | Application code, vectors, strings and assets. |
| `0x0800FC00–0x0800FE00` | 512 B | OpenLCR safe persistence page: calibration record at `+0x00`, settings record at `+0x20`. |
| `0x0800FE00–0x08010000` | 512 B | Stock calibration page, never erased or programmed by standard builds. |

Writable statics must be zero-initialized (`.bss` only); the linker asserts
that `.data` is empty because the raw binary has no separate RAM load segment.
The build script enforces `BASE + len(image) <= 0x0800FC00`.

### Experimental full-flash profile (`lcrp1_full.ld`, `--full-flash`)

The experimental profile targets the full application window
`0x08001800–0x08010000` with `OPENLCR_FULL_FLASH=1` and compiles out flash
persistence. It exists to evaluate the available space; it is not the final
persistence layout. See [roadmap](roadmap.md) for the planned redesign.

## Module layout

| Path | Responsibility |
| --- | --- |
| `include/config.h` | Version, `__DATE__`-based build date, language selection, feature switches, factory defaults. |
| `include/board/`, `src/board/` | N32G032 register map/board clocks, power, inputs, ADC, probe, timing and ST7735 LCD. |
| `include/measure/`, `src/measure/` | Stock-order measurement/classification, calibration, inductance tables, manual modes and DHT11/DHT22. |
| `include/storage/`, `src/storage/` | Settings validation/migration and safe-page flash persistence. |
| `include/ui/`, `src/ui/` | i18n string tables/UTF-8 helpers, UI assets/fonts, renderers and Tools/Sensors menu. |
| `include/ir/`, `src/ir/` | PC14 IR switch, IR capture, multi-protocol decode, NEC decoder and IR Info screens. |
| `include/system/`, `src/system/` | Vector table/reset startup, freestanding ABI helpers and integer math. |
| `src/main.c` | Boot sequence, calibration gate, 5 ms tick loop, battery/auto-off, state machine and routing. |

Headers are included by basename across the domain folders; `build.py` adds
every include directory and discovers sources recursively sorted by basename to
keep link order deterministic. See [firmware/README.md](../firmware/README.md)
for details.

## Boot and main loop

1. Reset initializes MSP (`0x200018C8`), clocks and board peripherals, then
   loads settings and the calibration record read-only.
2. If no valid calibration record exists, the open-socket calibration wizard
   runs (PB3 bracketed, validation with defaults fallback).
3. The main loop runs on a 5 ms TIM6 tick with 20 ms debounced inputs,
   battery supervision (5 s low-battery countdown), configurable auto-off and a
   state machine for idle, measurement, Zener measurement and dispatch.
4. Manual modes and the Tools/Sensors menu are serviced cooperatively so TEST
   and MODE remain responsive; long operations poll for cancellation where
   safe.

## Persistence (standard profile)

The safe page `0x0800FC00` is erased as a unit and both records are rewritten
and verified together:

- **Calibration** at page offset `0x00`: stock layout magic `0x4B6E4564` plus a
  16-byte payload (ADC scale and three timed-path bytes). Validation rejects
  implausible values and restores defaults.
- **Settings** at page offset `0x20`: magic, version, payload length, 8-byte
  payload `{buzzer_on, auto_off_code, averaging_code, test_mode,
  continuity_code, 0, 0, 0}` and CRC-32. Version-1 records migrate on load.

The official updater rewrites the final flash region, so the safe page is
invalidated on each reflash and calibration runs once on first boot.

## Planned full-flash persistence redesign

Not yet implemented. The intended layout is a single OpenLCR persistence page
at `0x0800FE00–0x08010000` with the application occupying
`0x08001800–0x0800FE00` (58,880 B):

- One CRC-32 protected, versioned record at `0x0800FE00`: magic `u32`,
  version `u32 = 1`, payload length `u32 = 32`, 16-byte calibration payload,
  8-byte settings payload, 8 reserved zero bytes, CRC-32 over the first 44
  bytes (48 bytes total, rest of page `0xFF`).
- The stock record at `0x0800FFD0` is never read or treated as stock.
- The carrier always uses 116 packets and zero-fills/resets the persistence
  page; no stock bytes are copied into it.

## Input and UI model

- **PC13 TEST**, **PF7 MODE/ZENER**, **PC14** transistor/IR switch.
- In component mode (PC14 low), short MODE toggles Zener mode; in IR mode
  (PC14 high), short MODE cycles IR screens and Zener is never enabled.
- Long MODE in idle opens Tools. In menus, TEST short = OK/edit, ZENER short =
  next/back, long ZENER = repeat next, long TEST = leave menu.
- Result titles use component nouns (`Capacitor`, `Resistor`, `Dual
  Resistors`); quantity labels remain Capacitance/Resistance/Inductance.

## Build-time configuration

`firmware/c/include/config.h` centralizes `OPENLCR_VERSION`,
`OPENLCR_BUILD_DATE`, `OPENLCR_LANG` (one language per image), feature
switches (`SERIAL_DIAG`, `CAL_REPORT`, `TEST_BEEP`, `MENU`) and defaults.
Translations live in data-only files under `firmware/c/lang/`; visible strings
use `text_id_t` IDs and `LCR_TR(id)`.

See [firmware/README.md](../firmware/README.md) for build commands, runtime
details and safety boundaries, and [roadmap.md](roadmap.md) for deferred work.

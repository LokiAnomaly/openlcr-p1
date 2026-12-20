# Firmware developer guide

This directory contains the OpenLCR-P1 C11 firmware sources, build script and
packaging/transfer helper. The active firmware is the clean-room tree under
[c/](c/) (OpenLCR v0.12.0 / build v29).

## Layout

| Path | Purpose |
| --- | --- |
| `c/include/config.h` | Firmware version (`0.12.0`), `__DATE__`-based build date, language selection, feature switches and factory defaults. |
| `c/include/board/` | N32G032 register/board headers, ADC, inputs, LCD, probe and timing interfaces. |
| `c/include/measure/` | Measurement, calibration, inductance tables, manual modes and DHT interfaces. |
| `c/include/storage/` | Settings and safe-page flash storage interfaces. |
| `c/include/ui/` | String IDs/i18n, menu and UI asset interfaces. |
| `c/include/ir/` | IR capture, IR protocol decode and NEC interfaces. |
| `c/include/system/` | Freestanding math/runtime interfaces. |
| `c/src/main.c` | Boot sequence, calibration gate, main loop and state-machine routing. |
| `c/src/board/` | Board/clock/power, inputs, ADC, probe, timing and ST7735 LCD drivers. |
| `c/src/measure/` | Measurement engine, calibration, inductance tables, manual modes and experimental DHT11/DHT22. |
| `c/src/storage/` | Settings validation/migration and safe-page flash persistence. |
| `c/src/ui/` | i18n lookup, UI assets/fonts, renderers and Tools/Sensors menu. |
| `c/src/ir/` | IR capture, multi-protocol decode and NEC decoder. |
| `c/src/system/` | Vector table/reset startup, freestanding ABI runtime and integer math. |
| `c/lang/lang_en.inc` | Data-only English string table. |
| `c/lcrp1.ld` | Standard Cortex-M0 linker script; hard guard below the protected calibration page. |
| `c/lcrp1_full.ld` | Experimental full-flash linker script (`0x08001800–0x08010000`); used only with `--full-flash`. |
| `build.py` | Clang + LLD build (no libc/libgcc). `build(directory, build_date=None, full_flash=False)` can pin `OPENLCR_BUILD_DATE` for release tests. Sources are discovered recursively and sorted by basename so folder moves do not alter link order or the byte-identical image. |
| `flash.py` | Registers reviewed raw hashes, builds the 59,324-byte carrier and performs explicit-port transfers. `--full-flash` selects the experimental profile; no port means no upload. |

## Building and testing

```bash
make test                 # host logic + build + updater + parser tests
make build                # builds artifacts/v29/openlcr.bin (standard v29)
make full-flash           # builds artifacts/v29-full/openlcr.bin (experimental, no upload)

python3 firmware/flash.py APP_LCR-P1-EN_V1.2.0_261111.bin \
    artifacts/v29/openlcr.bin --output artifacts/v29/openlcr-usb.bin
python3 firmware/flash.py APP_LCR-P1-EN_V1.2.0_261111.bin \
    artifacts/v29-full/openlcr.bin --full-flash \
    --output artifacts/v29-full/openlcr-full-usb.bin
```

The build uses Clang (Xilinx Vivado 2025.2 Clang 16 auto-detected, or
`OPENLCR_CLANG`) and `ld.lld` (`OPENLCR_LLD`). The image links at
`0x08001800`; the linker and `build.py` reject any standard image reaching the
safe calibration/settings page `0x0800FC00` or changing the vector-table
contract. Writable statics must be zero-initialized (`.bss` only); the linker
asserts that `.data` is empty because the raw binary has no separate RAM load
segment.

Release artifact v29: raw `artifacts/v29/openlcr.bin` is 58,222 bytes, reset
`0x0800E0CD`, SHA-256
`d366076c97fc15290e2d4cdb258076090e63106caa78865ba60731f9532800e5`;
carrier `artifacts/v29/openlcr-usb.bin` is 59,324 bytes, SHA-256
`3890d9563f83568661365342befacd05943799126732de72224cb439283120be`.
Usable app space is `58,368` bytes (`0x08001800–0x0800FC00`), leaving 146 bytes
free before the safe page; `.bss` is 1,224 bytes.

## Experimental full-flash profile

`make full-flash` / `firmware/build.py --full-flash` builds a separate
experimental image using the entire `0x08001800–0x08010000` flash window
(59,392 B). It sets `OPENLCR_FULL_FLASH=1`, links with `c/lcrp1_full.ld` and
compiles out persistent flash erase/program code (`storage_*` are RAM-only
no-ops). It starts calibration with validated defaults in RAM without reading
either persistent record. Without `--port`, `flash.py --full-flash` is offline
packaging only; with `--port` it requires `--confirm-test-device` and the
verified CH341 bridge. It allows the final USB packet to differ from stock.

The full-flash v29 image is 56,906 B, SHA-256
`8871397808db452ae5a53cbe7d582cf32a108b655b32bd8cc8856d8e8ec4f86c`, using
95.81 % of the window (2,486 B free). This is the current tester image. The
standard build remains 58,222 B / 58,368 B (99.75 %, 146 B free). The planned
single-page persistence redesign is described in
[../docs/roadmap.md](../docs/roadmap.md).

## Safety boundaries and persistent storage

- **Standard builds:** the protected stock calibration page
  `0x0800FE00–0x08010000` is never erased or programmed. The only persistent
  record used by custom firmware is the safe 512-byte page at `0x0800FC00`.
- **Safe-page layout:** calibration record at `0x00` (stock layout: magic
  `0x4B6E4564` + 16-byte payload) and settings record at `0x20` (magic,
  version `2`, payload length `8`, payload `{buzzer_on, auto_off_code,
  averaging_code, test_mode, continuity_code, 0, 0, 0}`, CRC-32). The page
  erases as a unit, so settings and calibration are always rewritten together
  and verified.
- **Migration:** version-1 records (4-byte payload) are still validated and
  loaded; existing buzzer/auto-off/averaging choices survive, new fields take
  defaults, and the next save writes version 2.
- **Calibration validation:** ADC scale must be `3000..7000` and timing bytes
  `1..200`; implausible results restore defaults (scale `4940`, zero timing)
  and are never persisted. Records with an invalid scale are rejected on load.
- **Calibration flow:** `run_calibration_flow()` raises PB3 and waits 20 ms
  before the open-probe check, holds PB3 through calibration and lowers it on
  skip/completion. Calibration runs at first boot or from Tools → Calibration
  → TEST recalibrate; TEST in IR mode does not start calibration. MODE skips.
- **PB3 / relay:** PB3 is the likely measurement relay/frontend control,
  driven low/config-output at the top of `lcr_init()`. Automatic measurements
  raise it for the active cycle; manual modes raise it once while active and
  release it on Hold/menu/mode change/low-battery/power-off.
- **`PF6`:** Zener boost enable is driven low at boot and outside Zener mode.
- **Transfer confirmation:** `flash.py` requires `--confirm-test-device` and
  validates the CH341 bridge (`1a86:7523`). Never transfer firmware without
  fresh explicit confirmation and port selection. The v29 standard carrier and
  the experimental full-flash image were both transferred to `/dev/ttyUSB0`
  with bootloader ACK `ac 55 03 04`; the tester currently runs the full-flash
  image.
- Standalone builds keep USART1 diagnostic chatter compiled out.

## Configuration and localization

`c/include/config.h` centralizes `OPENLCR_VERSION`, `OPENLCR_BUILD_DATE`
(defaults to `__DATE__`; About converts it to ISO `yyyy-mm-dd`), `OPENLCR_LANG`
(one language per image, default English), feature switches (`SERIAL_DIAG`,
`CAL_REPORT`, `TEST_BEEP`, `MENU`) and factory defaults. Every visible label
uses a `text_id_t` ID and `LCR_TR(id)`. Language files live under `c/lang/`
and contain only designated initializer string entries; `src/ui/i18n.c` owns the
table selection, lookup and UTF-8 helpers. To add a language, add
`OPENLCR_LANG_xx` to `config.h`, add a branch in `i18n.c` including the new
data file, and supply any non-ASCII glyphs through `ui_font_lookup()` in
`ui_assets.c` (optional `g_ui_extra_font[]`/`UI_EXTRA_FONT_COUNT` hook). Keep
translations within 21 cells (126 px at 6 px/cell); the host test checks the
English table and should be extended for new languages.

## Runtime overview

- **Boot:** settings defaults, board/clock/timers, inputs, ADC, read-only
  calibration load, settings record load (v2 or migrated v1), splash (FNIRSI
  logo + centered `OpenLCR v0.12.0`), then open-socket calibration if no valid
  record.
- **Main loop:** TIM6-paced 5 ms ticks, 20 ms debounced button events, battery
  supervision (5 s low-battery countdown), configurable auto-off, state machine
  `IDLE / BUSY_CHECK / MEASURE / ZENER_MEASURE / DISPATCH` plus the Tools menu
  and active manual mode service.
- **Inputs:** PC13 TEST, PF7 MODE/ZENER, PC14 transistor/IR switch. In
  component mode (PC14 low) short MODE toggles Zener mode; in IR mode (PC14
  high) short MODE cycles IR screens and never enables Zener (entering IR
  clears any active Zener/PF6). Long MODE in idle opens Tools in either mode.
  In Tools, TEST short = OK/edit/open, ZENER short = next/back, long ZENER =
  continuous next while held, and long TEST = leave menu to home (hold TEST
  again at home to power off). Hints list TEST first (`TEST:OK ZENER:Next`,
  `TEST:OK ZENER:Back`, `TEST:Recal ZENER:Back`, `TEST:Yes ZENER:No`).
  Flipping the PC14 switch while Tools is open saves and exits directly into
  that mode.
- **Buzzer:** PB8 uses AF5 (`TIM8_CH1`) via `GPIOB_AFRH`, with TIM8 `BDTR`
  MOE bit15 and `CR1` ARPE+CEN enabled. The Buzzer setting gates
  confirm/TEST/result/IR-decode beeps and the continuous continuity tone.
- **Auto measurement:** six role permutations, classification paths, R/L and
  timing stages; pre-scan discharge/settle and a capacitor confirmation pass
  guard against residual-charge false classifications. Pressing TEST during
  the automatic component scan aborts it safely (discharge probes, wait for
  release, release PB3, return to idle); Zener's 2 s sample and post-scan
  dispatch acquisitions are not abortable.
- **Zener mode:** PF6 on, ADC channel 2 sampled/scaled with saturation; the
  Averaging setting multiplies the ADC sample count (1x/2x/4x = 10/20/40);
  reverse-insertion warning screen.
- **Manual modes / Sensors (component mode, PC14 low):** Tools → Sensors hosts
  DHT and Potentiometer modules (TEST toggles selected module On/Off, ZENER
  short selects row, long ZENER back). Tools → Test mode cycles the manual
  Auto/Continuity/Live R modes. Continuity/Live R/Potentiometer use the fast
  bounded per-pair `measure_manual_resistance()` primitive (one pair per main
  loop tick, cooperative TEST cancellation, short settling, no full-scan
  timing) so buttons remain responsive. Backdrops use stock-style green
  diagrams + colored numbered pads and partial value updates. Continuity
  displays resistance/threshold/`CONTINUITY`/`OPEN` and sounds a continuous
  tone in range with Buzzer on. Potentiometer reports total, wiper pin, L/R
  legs and position % in real time, tracks OK/WEAR (leg-sum vs total mismatch
  >20%) or OPEN, fault count and min/max span; short ZENER toggles a `Pot Info`
  page. Linear/log taper auto-recognition remains deferred (needs mechanical
  angle/controlled rotation reference). TEST short toggles Hold/Resume; Hold
  releases PB3/front-end and DHT power. Averaging 1x/2x/4x averages resistance
  measurement blocks; auto component scan stays single-pass.
- **Experimental DHT11/DHT22:** Sensors page hosts the single `DHT` module
  (legacy persisted DHT11/DHT22 modes migrate to auto DHT). Entering or
  resuming DHT probes the six 3-pin VDD/DATA/GND permutations in order
  (`V-D-G`, `G-V-D`, `G-D-V`, `V-G-D`, `D-V-G`, `D-G-V`) with a
  strong sense-pin pull-up retry, locks the successful mode and renders a
  white DHT22 / blue DHT11 icon with values. Short ZENER toggles `DHT Info`
  (type, pins, raw 5-byte hex, checksum, frames/errors, last status); TEST
  rechecks when absent. DHT remains experimental: an external 4.7k–10k DATA
  pull-up is recommended and frontend current/voltage limits are unverified.
- **IR mode:** PC14 high selects IR; TIM4/EXTI capture and multi-protocol
  decode (NEC, RC6 and others), waveform/Info screens, optional decode beep.
- **Tools menu:** flat paged overlay with Test mode, Averaging, Continuity
  threshold, Backlight, Buzzer, Auto-off, Calibration, Diagnostics, Sensors,
  Restore defaults and About. Settings save to the safe page with CRC-32.

## Deferred / not yet implemented

- Planned full-flash single-page persistence redesign (see
  [../docs/roadmap.md](../docs/roadmap.md)).
- Forced component-class Test modes, curve tracer/capacitor discharge graphs,
  potentiometer linear/log taper auto-recognition.
- Extra languages/glyphs, further IR protocols/RC6 modes, 433 MHz.
- USB companion/UART telemetry (see [../docs/usb-companion.md](../docs/usb-companion.md)).
- Auto-scan multi-pass averaging and bench verification of v29 manual/DHT
  changes.

See [../docs/architecture.md](../docs/architecture.md) for the module and
memory overview and [../docs/recovery.md](../docs/recovery.md) for flashing
safety.

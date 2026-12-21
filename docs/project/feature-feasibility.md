# Prioritized feature feasibility

> **Current direction (2026-12-22):** standalone functionality first, with
> PC-link groundwork now active. USART1 TX/RX is hardware-verified at
> 115200 8N1 through the CH341 bridge; the planned protocol is compact binary,
> not JSON. **OpenLCR v0.17.0** is built and tested as a single standard
> profile. The current build includes fast automatic-scan probe discharge,
> calibration-only external-voltage rejection, and **no external battery
> voltage reading** (removed entirely after safety/benefit audit; internal
> low-battery ADC supervision remains), the original stock ZIF/pinout layout
> restored on non-Zener identification screens under the shared header,
> `Zener Diode`/`Vz:` UI with idle `Vz: --` + `TEST: Measure` placeholder on
> the same row as the result voltage, DHT/Potentiometer Info pages
> (redundant Continuity/Live-R pages removed), Tools UI with Measurements
> submenu (left title, divider, page badge, same row spacing, shared
> `TEST:OK ZENER:Next` hint, hold-ZENER continuous scrolling, partial
> Tools/submenu redraws, and direct IR return when selecting a manual
> function with PC14 high), aligned Pot Info/main `OPEN` prompt without
> identical redraws, IR History TEST reset, auto-off hold protection,
> two-sample low-battery filtering, calibration timing validation on load,
> Tools → Measurements submenu (Continuity/Live R/DHT/Potentiometer), shared
> result/manual/menu headers, press/menu-repeat beeps,
> hierarchical long-TEST back, manual-mode Zener suppression, Pot Info
> analyzer (wiper/legs/position/span/faults/WEAR/OPEN with partial-glyph value
> refresh preserving unchanged OHM/`%` glyphs and shifted `Mis:`/`Err:` fields),
> DHT Info diagnostics, and Capacitor/Resistor titles. Removed unused
> `STR_OPEN_HINT`, subset the English font to 75 glyphs
> with an index map, removed `OPENLCR_FEATURE_TEST_BEEP` and
> `OPENLCR_FEATURE_MENU` compile switches (runtime Tools → Buzzer setting plus
> `OPENLCR_DEFAULT_BUZZER_ON` config default), and cleaned duplicate
> ADC/probe/measure/render/menu/runtime helpers. UI, probe, calibration, ADC
> and board modules use `-Oz`. Curve tracer/capacitor
> discharge graphs, pot linear/log taper recognition (needs a mechanical angle
> reference) and forced component-class Test modes are deferred as
> measurement-path/hardware work. DHT11/DHT22 support remains in Tools → Measurements with
> an external 4.7k–10k DATA pull-up recommended; wrong candidates briefly bias
> the sensor through frontend resistors and pin current/voltage remain
> unverified. The firmware stores calibration and settings on the final flash
> page `0x0800FE00–0x08010000`; the application window is
> `0x08001800–0x0800FE00`. Remaining deferred: forced classes, curve/discharge
> graphs, pot taper auto, extra languages/glyphs, PC companion implementation, further IR
> protocols/RC6 modes, 433 MHz, auto-scan multi-pass averaging and bench
> verification. The estimates below are planning guidance, not a commitment
> to implement every item now.

Sizes are rough incremental firmware code/data and peak RAM estimates in
bytes for small compiled implementations. They are planning estimates, not
measurements from a build. The stock address space has no verified
executable expansion area. Even a small compiled change requires measured
reuse, optimized replacement code or a new firmware layout with verified
boot/calibration constraints.

| Priority and feature | Feasibility and firmware work | Dependency | Est. flash / RAM | Risk and validation | Practical benefit |
| --- | --- | --- | ---: | --- | --- |
| High · USB serial result output | Promising. USART1 TX/RX verified; acquire result into `g_measure`, serialize a compact binary result, and keep rendering separate. | PC-mode shell, binary framing, result field mapping. | 1,300–2,500 / 32–160 | Recheck sustained traffic, mode entry/exit, button lock and probe timing; keep ≥800 B free. | Programmatic logging and companion control. |
| High · Continuous measurement | Conditional. Requeue a completed cycle through the stock state machine and wait for idle/discharge. | Verified analog drive/discharge and duty limits. | 100–450 / 8–32 | Retest charge accumulation, sustained load, battery draw and hot swapping. | Observe intermittent or drifting components. |
| High · Power-off timeout | Promising. Stock `TIM6` (~5 ms tick) compares `u32[0x200006F0]` against `0x2EE0` (12,000 ticks ≈ 60 s) at `0x0800613A`; the early bring-up image verified `PA8` latch & `PB9` backlight off. | Persistent setting UI & low-battery coordination. | 120–500 / 8–32 | Confirm timeout, long/short presses, low battery and discharge before off. | Bench sessions and battery life. |
| High · Result formatting | Promising. Patch reviewed format/digit handlers after offline field mapping. | Display font and stock scales. | 80–450 / 0–32 | Golden values at all unit thresholds and clipping limits. | Fewer ambiguous readings. |
| High · English localization | Feasible offline for bounded strings. Preserve allocation, glyphs and full reference map. | 128×128 layout and original font. | 0–250 / 0–16 | Visual check every affected screen and rollback. | Clearer labels. |
| High · Battery indication | Internal ADC8 low-battery supervision is implemented with two-sample filtering. External battery voltage reading was removed as unsafe/low-value. | True divider/reference for internal pack only. | Implemented / 0 | Hardware-verify internal divider thresholds only. | Low-battery warning. |
| Medium · Measurement averaging | Promising for repeats of a stable class. Average fixed-point values post-acquisition. | Repeat mode/timing, correct units and overflow bounds. | 120–350 / 16–64 | Compare noise and bias, reset on class/range changes. | More stable numbers. |
| Medium · Min/max/avg | Promising. Maintain bounded per-session aggregates. | Reliable sample completion and units. | 140–400 / 16–64 | Saturation, count wrap and session reset tests. | Quick component stability view. |
| Medium · Tolerance evaluation | Promising. Compare nominal value and integer limits in common units. | User entry or host-supplied reference, input/UI semantics. | 180–700 / 16–64 | Validate boundary rounding and unit mismatches. | Fast component sorting. |
| Medium · Graphical interface | Conditional. Reuse 128×128 primitive drawing and available glyphs. | Display geometry and confirmed controller. | 300–3,000 / 24–256 | Use small drawing buffers and test frame time and clipping. | Readability and fewer screens. |
| Medium · Display brightness | Conditional. Stock `TIM8` (`0x0A8C` = 2.7 kHz, shared with `PB8` buzzer) sets `ARR=369` while `0x08005414` writes `min(level, 10) × 270` (saturates above level 1–2 at 48 MHz). Scale duty to `ARR` (or use `PB9` PWM) in custom HAL. | Scope check of `PB9` driver and flicker vs buzzer. | 100–350 / 4–24 | Check visibility, current, flicker, buzzer interaction, and boot/off defaults. | Better viewing and battery use. |
| Medium · History | Use a fixed RAM ring or stream to the host. Evaluate local persistence after measuring available RAM. | Measured stack headroom and storage allocation. | 200–700 / 16–32 per sample | Bounds, power loss, overflow and any flash wear. | Compare recent measurements. |
| Medium · Diagnostics/calibration screen | Promising as a read-only view over verified state fields. | Calibration layout and meaningful units. | 160–900 / 16–64 | Verify screen values against dump and original calibration. | Easier fault isolation. |
| Advanced · Remote trigger | Conditional. Add bounded receive parser and idle-state gate. | Bridge-to-MCU RX continuity and separation from bootloader. | 350–1,200 / 32–128 | Reject during busy/discharge/upgrade and test disconnects and malformed input. | Remote bench control. |
| Advanced · JSON/CSV stream | Promising after TX test. Send one compact fixed-point JSON line per result and convert to CSV on the host. | Bounded formatting and stable units. | 250–900 / 32–160 beyond simple TX | Test framing, latency, truncation and labels. | Interoperable machine-readable data. |
| Advanced · Linux lab integration | Promising after protocol stabilization. Adapters in host software. | Stable discovery and live capture. | 0 / 0 incremental | Test representative Linux serial stacks and replay captured sessions. | Integrates with existing tools. |
| Advanced · Automated characterization | Conditional. Sequence controlled repeated tests and external fixtures. | Proven frontend limits and safe remote trigger. | 500–2,000 / 64–256 | Test stress, abort, temperature and sample repeatability. | Batch comparison and repeatable fixtures. |
| Advanced · Measurement algorithms | Research. Recover equations and calibration dependencies before replacing calculations. | Schematic/parts, reference fixture data and recovery. | 200–6,000 / 16–512 per selected feature | Calibrate, compare old/new over full limits and protect the analog frontend. | Accuracy and known error bounds. |
| Advanced · Fully open replacement | Long-term. Incremental BSP, drivers, acquisition, classification and UI. | Confirmed MCU/package, boot handoff, calibrated frontend and reproducible recovery. | 20–54 KiB / 3–10 KiB target | Hardware-in-loop regression, fault handling and safety at every stage. | Maintainable firmware and instrument integration. |

Same-allocation branding is feasible offline within the confirmed 93×18
monochrome startup resource. The existing LG0.1 test is the minimal
visible experiment. Recovery verification takes priority over releasing
a replacement bitmap or any on-device serial change.

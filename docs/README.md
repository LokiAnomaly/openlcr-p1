# Documentation

Start with the [project README](../README.md) for the overview and quick start.
Component guides live with their code:

| Guide | Scope |
| --- | --- |
| [Development workflow](development.md) | Build/test/package loop, build constraints, version updates and commit hygiene. |
| [Firmware developer guide](../firmware/README.md) | Firmware layout, build constraints, configuration, runtime and safety boundaries. |
| [Tooling guide](../tools/README.md) | Unified `openlcr` CLI: build, inspect, package, ports and flash. |
| [Recovery and calibration safety](recovery.md) | Upgrade mode, calibration after flashing, rollback and known limitations. |

## Firmware

- [Architecture](firmware/architecture.md) — module layout, boot flow, memory and persistence.
- [Memory map](firmware/memory-map.md) — stock and OpenLCR flash/RAM layout.
- [Measurement algorithms](firmware/measurement-algorithms.md) — stock measurement flow and OpenLCR implementation anchors.
- [RAM map and diagnostics](firmware/ram-and-diagnostics.md) — stock RAM use, class dispatch, buzzer and USART1 diagnostics.

## Hardware

- [Hardware pinout](hardware/pinout.md) — logical MCU pin map, evidence and confidence.
- [MCU identification](hardware/mcu-identification.md) — N32G032 evidence and open questions.
- [Input, power and display](hardware/input-and-power.md) — tick, power-off, backlight, display orientation and input analysis.

## Protocols

- [Bootloader protocol](protocols/bootloader.md) — stock updater framing, reply rule and Linux implementation.
- [PC-link companion protocol](protocols/usb-companion.md) — compact binary contract for PC Mode measurements, control, diagnostics, settings and bounded raw snapshots; hardware link verified, firmware integration pending.

## Project

- [Roadmap](project/roadmap.md) — current state, deferred work and verification gates.
- [Feature feasibility](project/feature-feasibility.md) — prioritized feature assessment.

# Application memory map

Intervals use inclusive starts and exclusive ends. Flash addresses refer to the
mapped image and do not describe updater erase operations.

## Stock v1.2.0 image

| Interval | Length | Finding |
| --- | ---: | --- |
| `[0x08000000, 0x08001800)` | 6,144 B | Pre-application space (bootloader). Not part of the update image. |
| `[0x08001800, 0x080018C0)` | 192 B | 48 vector words. |
| `[0x080018C0, 0x0800EE50)` | Mixed | Startup, drivers, runtime, UI and measurement code with literal pools, strings and inline tables. |
| `[0x0800EE50, 0x0800EECC)` | 124 B | Frontend selector/constant tables. |
| `[0x0800EECC, 0x0800F04E)` | 386 B | Three bitmap records. |
| `[0x0800F04E, 0x0800F4C2)` | 1,140 B | Printable ASCII glyphs (95 × 12 bytes). |
| `[0x0800FAE8, 0x0800FB08)` | 32 B | Two Arm scatter-initialization records. |
| `[0x0800FB08, 0x0800FFBC)` | 1,204 B | Compressed RW payload. |
| `[0x0800FFBC, 0x0800FFD0)` | 20 B | Gap before the known persistent byte; device contents unknown. |
| `[0x0800FFD0, 0x0800FFE4)` | 20 B | Stock persistent calibration record (magic at `FFD0`, 16-byte payload at `FFD4`). |
| `[0x0800FFE4, 0x08010000)` | 28 B | Outside the image; further tail usage unknown. |
| `[0x20000000, 0x2000070C)` | 1,804 B | Decompressed initial RW data. |
| `[0x2000070C, 0x200018C8)` | 4,540 B | Zeroed startup region (`.bss`, runtime state and stack). |
| `0x200018C8` | — | Initial MSP and zeroing endpoint. |

The application writer divides by `0x200` to locate a 512-byte flash page.
The final page `[0x0800FE00, 0x08010000)` contains application RW payload bytes
in stock and the persistent record.

## OpenLCR standard profile

| Interval | Length | Use |
| --- | ---: | --- |
| `[0x08001800, 0x0800FC00)` | 58,368 B | Application image (v29 uses 58,222 B, leaving 146 B). |
| `[0x0800FC00, 0x0800FE00)` | 512 B | OpenLCR safe page: calibration at `+0x00`, settings at `+0x20`. |
| `[0x0800FE00, 0x08010000)` | 512 B | Protected stock calibration page; never erased or programmed by standard builds. |

## OpenLCR experimental full-flash profile

Currently `[0x08001800, 0x08010000)` with persistence compiled out
(`lcrp1_full.ld`, FLASH length `0xE800`). The planned redesign uses
`[0x08001800, 0x0800FE00)` for the application and
`[0x0800FE00, 0x08010000)` for a single OpenLCR persistence page; see
[architecture.md](architecture.md) and [roadmap.md](roadmap.md).

See [N32G032 part and memory options](https://nsing.com.sg/uploads/Microcontrollers/N32G032xx_V2.5.0/2-Datasheet/EN_DS_N32G032_Series_Datasheet_V2.4.1.pdf).

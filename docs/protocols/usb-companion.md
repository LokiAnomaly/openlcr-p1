# Linux measurement companion and proposed protocol

> **Status 2026-12-22:** UART/companion work is **active**. The hardware link
> is verified: USART1 PA9 TX and PA10 RX work at 115200 8N1 through the CH341
> USB bridge, including sustained full-duplex traffic. The default standalone
> build still compiles out USART1 bring-up
> (`OPENLCR_FEATURE_SERIAL_DIAG=0`); RX and the echo test currently live on
> the `playground/uart-link` branch. The text record below is historical; the
> planned protocol is now compact binary framing, not JSON lines.

Normal instrument startup already initializes USART1 at 115200 baud with
PA9 in AF4. The variadic text formatter at `0x08008F98` supplies the TX
callback at `0x0800B2D0`. The component scan calls it with a Check Pin
banner then three one-based pin numbers.

## Verified link (2026-12-22)

A temporary echo build proved the complete normal-mode path:

- boot banner received;
- short-line, printable-ASCII and binary-burst echo byte-exact;
- a 16 KiB sustained echo passed with an exact match at **11.33 KB/s**;
- all byte values `0x00–0xFF` passed;
- idle heartbeats arrived across repeated host reconnects.

PA10 is configured as AF4 input with pull-up. The CH341 port occasionally
re-enumerated between host runs; the companion must reopen the port and
re-handshake rather than assume one open lasts. Because the CH341 is a
generic bridge, port selection must be explicit and the device must identify
itself through the protocol.

## Current direction

- **Binary framing**, not JSON: a small header with sync bytes, length,
  sequence, command, bounded payload and CRC.
- **Device acquires and classifies**, then sends fixed-point engine fields,
  roles/pins and flags. The PC formats units, history, statistics and export.
- **PC mode** is an explicit device mode: LCD shows only `PC Mode`, buttons
  are locked except a long TEST exit, and measurements run without drawing
  results.
- **Measurement/render split:** `measure_dispatch_acquire()` fills
  `g_measure` and `dispatch_kind`; `measure_dispatch_render()` only draws.
  The PC link can reuse the same acquired state without duplicating logic.
- **No raw ADC streaming** in the baseline. A compact result snapshot is
  cheap; arbitrary waveform capture would need a separate, targeted profile.
- **Firmware update stays separate** in `tools/openlcr.py` / the bootloader,
  never mixed into the companion protocol.

## Proposed OpenLCR/1 record

The first on-device version would emit one record per completed result via
the existing TX peripheral, after returning the analog frontend to an
idle state. Each UTF-8 line starts with `OpenLCR/1 `, contains one JSON
object, and ends with LF (CR-LF accepted). Max total length is 1,024 bytes.
For a first hook keep lines below 160 bytes when possible and use a
bounded formatter. Other lines can contain stock diagnostic text.
No receive commands or update traffic are defined.

```text
OpenLCR/1 {"seq":7,"kind":"resistor","pins":{"1":"terminal","3":"terminal"},"readings":{"resistance":{"value":4702,"exp":-1,"unit":"ohm"}}}
```

- `seq` is an unsigned 32-bit sequence number that increments for completed
  results. A reconnect or reset can start a new sequence. The host can
  later record gaps or a session boundary.
- `kind`, reading names and pin role values are lowercase identifiers
  using letters, digits and underscores, beginning with a letter, up to 32
  characters. `pins` contains confirmed socket labels `1`, `2`, `3` as
  applicable. An empty map is valid when pinout is unavailable.
- Each reading carries an int32 mantissa `value`, decimal exponent `exp`
  from -18 to 18, and an SI `unit` of `ohm`, `F`, `H`, `V`, `A`,
  `ratio` or `percent`. Interpret it as `value × 10^exp` in that unit.
  The example is 470.2 Ω. Fixed-point fields preserve the firmware's
  precision and remove ambiguity from prefixes and locale.
- Readers reject malformed records, duplicate JSON keys, unsupported
  units and truncated frames. Additional records already written to
  stdout remain available if a later record fails.

## Linux prototype

The Python CLI parses saved captures or stdin and exports JSON Lines
or one CSV row per reading. It can be exercised with the example above
before firmware or serial changes.

```bash
python3 -m companion.measurements capture.txt
python3 -m companion.measurements capture.txt --format csv
```

Once stock traffic is confirmed, add explicit port selection and a
read-only transport. A normal-mode VID/PID by itself is insufficient to
uniquely detect this instrument because the WCH bridge is generic.
Live display and session logging can build on the parser, followed by
pinout rendering and inventory export once the record format is stable.
Remote trigger requires separately validated RX, a strictly bounded
command channel, an idle-state interlock, and confirmation that no command
aliases the upgrade protocol. Keep existing stock update integration as
a distinct operation with its current validation and confirmation.

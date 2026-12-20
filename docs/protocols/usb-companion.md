# Linux measurement companion and proposed protocol

> **Status 2026-12-20:** UART/companion work is **deferred**; a future Linux
> Python/GUI companion is planned to interface with and control the tester.
> The default standalone build compiles out the stock `Check Pin` chatter and
> boot banner/`cal:` report (`OPENLCR_FEATURE_SERIAL_DIAG=0`,
> `OPENLCR_FEATURE_CAL_REPORT=0` in `firmware/c/include/config.h`) while
> keeping the USART1 driver for later use. The protocol below is a proposal
> only.

Normal instrument startup already initializes USART1 at 115200 baud with
PA9 in AF4. The variadic text formatter at `0x08008F98` supplies the TX
callback at `0x0800B2D0`. The component scan calls it with a Check Pin
banner then three one-based pin numbers. This supports a first passive
test using the **stock** firmware. It establishes an MCU TX path and
stock diagnostics. Availability on USB and the bridge's normal-mode
supply and wiring are still open.

## First connection milestone

Compare USB enumeration in normal application and upgrade modes without
opening the unit. If the stock application exposes a serial interface, listen at
115200 8N1 during a regular measurement while accounting for modem-line
changes on open. The Check Pin banner and pin sequence would confirm the
existing USB logging path. USB silence leaves the bridge's normal-mode
routing and power unresolved. Internal PA9 or bridge-side probing belongs
on a matching spare.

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

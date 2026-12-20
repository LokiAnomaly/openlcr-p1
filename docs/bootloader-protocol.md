# Updater protocol review

I unpacked `BootTool.exe` statically as a .NET single-file apphost; I did
not execute it. The embedded `BootTool.dll`
is 146,432 bytes at host file offset `0x34000` and has SHA-256
`f9e7081ae838f7afce3b24a3dcce92bf97cdd416e3ae3918952b7afc1d90d89d`.
The parser recovered the bundle marker at `0x21C70` and manifest at
`0x4446A0`, version 6.0 with 63 entries. It decodes the PE CLR directory,
method metadata and selected CIL instructions.
[ECMA-335 metadata and CIL standard](https://ecma-international.org/publications-and-standards/standards/ecma-335/)

| Behavior | Disassembled CIL | Linux implementation |
| --- | --- | --- |
| Baud and format | MethodDef 47 IL_004E and IL_0150 set 115200. MethodDef 37 IL_003E–IL_0069 sets 8 data bits, one stop, no parity. | Raw 115200 8N1 with flow control disabled. |
| Start | MethodDef 47 IL_0065–IL_008E emits `AC 55 02 03`. IL_0099 closes COM. | Writes four bytes, drains, waits 2 ms and closes. The 2 ms dwell is a Linux adaptation. |
| Reconnect | IL_00E8–IL_00EA schedules a 10 ms async delay, then IL_0144–IL_0160 sets and reopens the port. | Sleeps 10 ms after close, then reopens the same path. |
| Blocks | IL_018A–IL_01D2 builds 512 bytes with FF via Enumerable.Repeat, inserts `78 56 34 12` at indices 508–511 and then copies firmware over the block. | Matches the ordering and rejects a premature aligned marker. |
| Terminal block | IL_01FA–IL_0262 appends a fresh FF/marker block when remainder is 0 or at least 509. Remainders 509–511 leave marker suffix bytes in the previous block. | Same framing, exercised across every remainder. |
| Reply | MethodDef 43 reads available text on the receive event and tries to resolve a response task. MethodDef 49 races it against a 20 s delay. MethodDef 47 IL_0372–IL_038D takes ASCII bytes and requires index 1 = 55, index 2 = 03. | Linux collects fragments up to the three-byte minimum, tests the same indices and uses a 20 s timeout after drain. |
| End | Windows closes serial after determining completion. | Closes on exit or transport error and leaves retry decisions to the operator. |

The Windows path can consume only the data available to its first completed
receive event. The Linux receive loop accumulates fragments. Linux lowers
DTR/RTS and clears buffers on open to configure its transport. Actual
modem-line transients, effective reopen time, first reply byte, total reply
length, ACK meaning and response timing still need a USB or logic capture.
The Linux updater has communicated with the device before, though I have
not captured that exchange myself.

For the known binary, data blocks are 115 full blocks plus a final block
of 444 firmware bytes, 64 FF bytes and a 4-byte marker. The outbound stream
including start is 59,396 bytes, SHA-256
`85c3a21b1e87cb28ce0c870d1354e9b14d321b530e418e5193322bca9ffe1b6b`.
Minimum 8N1 wire time is 5.16 seconds, before device work. The image contains
no match for the terminal marker.

The inspected Windows transfer has no address field, per-block ACK, host
hash, device read-back or verified CRC/signature exchange. An ACK alone
does not establish the flash contents or the status of the calibration page.
The Linux host does not pin firmware hashes; it validates image layout and
vectors and writes the final persistence page erased (`0xFF`). The CH341 match in sysfs
identifies a bridge driver/vendor family, and interactive confirmation remains
necessary for the existing stock flash path.

The existing `lcrp1.py` is used directly for offline inspect and dry-run.
The source is byte-identical to the vendor ZIP. `firmware/flash.py` builds
the carrier, validates image structure and requires explicit port and
confirmation for transfers. [Recovery prerequisites](recovery.md)

---


The calibration-record observation from 2026-12-19 still applies: after a
whole-image update, the stock record at `0x0800FFD0` reads back as erased
(`magic=FFFFFFFF`, payload zeros), consistent with final 512-byte page
padding. Stock responds with its calibration wizard; OpenLCR performs its own
open-socket calibration and stores its combined calibration/settings record on
its own persistence page at `0x0800FE00`.

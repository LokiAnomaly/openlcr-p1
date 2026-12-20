# Recovery and calibration safety

The owner's unit stays sealed. Recovery uses the existing USB updater path and
the stock v1.2.0 image; internal debug-pad or SWD work belongs on a matching
spare.

## Standard builds

The standard profile protects the stock calibration page
`[0x0800FE00, 0x08010000)`:

- The linker and `firmware/build.py` keep the application below `0x0800FC00`.
- Custom calibration and settings are stored on the safe page
  `[0x0800FC00, 0x0800FE00)`, which the official updater overwrites on every
  flash, so calibration runs once after flashing.
- `firmware/flash.py` requires the final protected USB packet to match stock
  byte for byte before producing or transferring a carrier.

## Experimental full-flash build

The current tester image is the experimental full-flash v29 build, which uses
the full `0x08001800–0x08010000` window and disables persistence. Packaging
and transfer require the explicit `--full-flash` flag, a reviewed hash,
`--port` and `--confirm-test-device`. It does not preserve the stock
calibration page. The planned single-page persistence redesign is documented
in [roadmap.md](roadmap.md).

## Update protocol and rollback

- Upgrade entry: power off, hold Zener, press TEST, then connect USB. The
  updater sends 512-byte blocks with `78 56 34 12` end markers and expects
  bootloader ACK bytes with `55 03` at indices 1–2. See
  [bootloader-protocol.md](bootloader-protocol.md).
- The Linux helper verifies the CH341 bridge (`1a86:7523`), requires an
  explicit port and confirmation, and never uploads without `--port`.
- There is no host read-back or verified CRC exchange in the updater protocol.
  An ACK does not prove flash contents.
- Keep the stock BIN and a known-good carrier. If a transfer fails, preserve
  the trace and device state, avoid automatic retransmission and immediate
  power cycling, and retry only on a confirmed target with an agreed recovery
  procedure.

## Calibration record observations

- The stock record occupies `[0x0800FFD0, 0x0800FFE4)` beyond the application
  BIN. A unit-specific record cannot be backed up from the update file alone.
- Whole-image updates write final-block `0xFF` padding over `0x0800FFD0`,
  which explains why stock shows its calibration wizard after an update.
- OpenLCR implements its own open-socket calibration flow on the safe page in
  standard builds and validates ADC scale/timing values before persisting.
- Preserving calibration across reflashes is not implemented; the planned
  full-flash layout intentionally resets the persistence page on every
  reflash.

## Known limitations

- Automated flash read-back and interrupted-transfer recovery are not
  established.
- The bootloader lives in `[0x08000000, 0x08001800)`, outside the supplied
  image; its integrity checks and recovery behavior are unknown.
- Read-protection/option-byte changes are not part of the workflow.
- Verify a rollback with stock startup and known-component measurements.

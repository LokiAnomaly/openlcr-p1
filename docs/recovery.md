# Recovery and calibration safety

Recovery uses the existing USB updater path and the stock v1.2.0 image;
internal debug-pad or SWD work needs a second unit.

## Standard build

The single standard profile uses the final flash page
`[0x0800FE00, 0x08010000)` as its persistence page:

- The linker and `tools/builder.py` keep the application below `0x0800FE00`.
- Calibration and settings are stored in one CRC-32 protected 48-byte record
  at `0x0800FE00`; the rest of the page stays erased (`0xFF`).
- `tools/openlcr.py` validates image layout and vectors and writes the final
  persistence packet as `0xFF` before producing or transferring a carrier. The
  official updater overwrites that page on every flash, so calibration runs
  once after flashing. OpenLCR images are not hash-pinned; transfer still
  requires `--port` and `--confirm-test-device`.

## Update protocol and rollback

- Upgrade entry: power off, hold Zener, press TEST, then connect USB. The
  updater sends 512-byte blocks with `78 56 34 12` end markers and expects
  bootloader ACK bytes with `55 03` at indices 1–2. See
  [bootloader protocol](protocols/bootloader.md).
- `tools/openlcr.py flash` verifies the CH341 bridge (`1a86:7523`), requires an
  explicit port and confirmation, and never uploads without `--port`.
- Stock recovery can package or flash the bundled v1.2.0 image unchanged
  through `tools/openlcr.py package APP_LCR-P1-EN_V1.2.0_261111.bin --output ...`
  or `tools/openlcr.py flash APP_LCR-P1-EN_V1.2.0_261111.bin --port ... --confirm-test-device`.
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
- OpenLCR does not read the stock record; it implements its own open-socket
  calibration flow and stores calibration and settings together on its
  persistence page, validating ADC scale/timing values before persisting.
- Preserving calibration across reflashes is not implemented; the updater
  erases the final persistence page on every reflash.

## Known limitations

- Automated flash read-back and interrupted-transfer recovery are not
  established.
- The bootloader lives in `[0x08000000, 0x08001800)`, outside the stock
  image; its integrity checks and recovery behavior are unknown.
- Read-protection/option-byte changes are not part of the workflow.
- Verify a rollback with stock startup and known-component measurements.

#!/usr/bin/env python3
"""Package OpenLCR-P1 firmware images for the FNIRSI USB update protocol.

Any structurally valid OpenLCR application image may be packaged.  The
standard layout keeps the application below the safe persistence page
(0x0800FC00), preserves the protected stock calibration page
(0x0800FE00-0x08010000) and requires the final USB packet to match stock byte
for byte.  A transfer never starts unless --port and --confirm-test-device are
both supplied.
"""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import lcrp1

APP_LIMIT = 0x0800FC00
CALIBRATION_PAGE_START = 0x0800FE00
VECTOR_WORDS = 48
MSP_TOP = 0x200018C8


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def write_exclusive(path, data):
    """Atomically publish data at path, refusing to overwrite anything."""
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".openlcr-",
                                     delete=False) as staged:
        temp = Path(staged.name)
        try:
            staged.write(data)
            staged.flush()
            os.fsync(staged.fileno())
        except BaseException:
            temp.unlink(missing_ok=True)
            raise
    try:
        os.link(temp, path)
    finally:
        temp.unlink()


def validate_image(image):
    """Validate the raw vector table and application placement."""
    if len(image) < VECTOR_WORDS * 4:
        raise ValueError("firmware image is too small for the vector table")
    if lcrp1.APP_BASE + len(image) > APP_LIMIT:
        raise ValueError("firmware image overlaps or exceeds the safe persistence page")
    vectors = list(struct.unpack_from(f"<{VECTOR_WORDS}I", image, 0))
    if vectors[0] != MSP_TOP or (vectors[1] & 1) == 0:
        raise ValueError("invalid vector table")
    for slot, vector in enumerate(vectors):
        if slot == 0:
            continue
        if vector == 0:
            if slot < 16:
                continue
            raise ValueError(f"external vector slot {slot} is zero")
        if (vector & 1) == 0 or not (lcrp1.APP_BASE + VECTOR_WORDS * 4
                                     <= (vector & ~1) < lcrp1.APP_BASE + len(image)):
            raise ValueError(f"invalid vector in slot {slot}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="original stock v1.2.0 firmware BIN or ZIP")
    parser.add_argument("firmware", type=Path, help="OpenLCR raw firmware BIN")
    parser.add_argument("--output", type=Path, help="write the packaged USB carrier here")
    parser.add_argument("--port", help="serial port for an explicit transfer")
    parser.add_argument("--confirm-test-device", action="store_true",
                        help="confirm the attached tester may be flashed")
    args = parser.parse_args()
    stock = lcrp1.read_firmware(args.stock).data
    image = args.firmware.read_bytes()

    try:
        validate_image(image)
    except ValueError as exc:
        parser.error(str(exc))
    if len(image) > len(stock):
        parser.error("firmware image is larger than the stock update carrier")
    packaged = image + stock[len(image):]
    blocks = lcrp1.wire_plan(packaged)
    stock_blocks = lcrp1.wire_plan(stock)
    protected = (CALIBRATION_PAGE_START - lcrp1.APP_BASE) // lcrp1.BLOCK_SIZE
    if len(blocks) != len(stock_blocks) or blocks[protected:] != stock_blocks[protected:]:
        parser.error("protected USB packet differs from stock")
    if args.output:
        write_exclusive(args.output, packaged)
    print(f"OpenLCR raw image {len(image)} bytes SHA-256 {sha256(image)}", flush=True)
    print(f"USB image {sha256(packaged)}", flush=True)
    print(f"{len(blocks)} packets. Protected final packet matches stock.", flush=True)

    if not args.port:
        return 0
    if not args.confirm_test_device:
        parser.error("test-device confirmation is required for transfer")
    port = lcrp1.choose_port(args.port)
    if (port.vendor, port.product) != ("1a86", "7523") or lcrp1.choose_port(args.port) != port:
        parser.error("the selected USB bridge differs from the reviewed target")
    print(f"Starting transfer on {port.path}.", flush=True)
    try:
        response = lcrp1.transfer(port.path, blocks)
    except (OSError, lcrp1.UpdaterError, KeyboardInterrupt) as exc:
        print(f"Transfer interrupted. Inspect the tester before any retry. {exc}", file=sys.stderr)
        return 2
    print(f"Bootloader acknowledgement {response.hex(' ')}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

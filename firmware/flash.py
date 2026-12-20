#!/usr/bin/env python3
"""Package OpenLCR-P1 firmware images for the FNIRSI USB update protocol.

The standard profile preserves the stock calibration page (0x0800FE00-0x08010000)
and requires the final USB packet to match stock byte for byte.  The
experimental full-flash profile is an explicitly reviewed image that may replace
that page; it never performs a transfer unless --port and --confirm-test-device
are both supplied.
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

CALIBRATION_PAGE_START = 0x0800FE00
FULL_FLASH_END = 0x08010000
# The last 512-byte USB block reserves its final four bytes for the protocol
# end marker, so a packaged full-flash image can occupy at most this end.
FULL_FLASH_PACKAGE_END = FULL_FLASH_END - 4
VECTOR_WORDS = 48
MSP_TOP = 0x200018C8

FIRMWARE_SHA256 = {
    "d366076c97fc15290e2d4cdb258076090e63106caa78865ba60731f9532800e5":
        "OpenLCR-P1 v29 / OpenLCR v0.12.0",
}

FULL_FLASH_SHA256 = {
    "8871397808db452ae5a53cbe7d582cf32a108b655b32bd8cc8856d8e8ec4f86c":
        "OpenLCR-P1 v29 experimental full-flash build (persistence disabled)",
}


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


def _validate_full_flash_layout(image):
    if len(image) < VECTOR_WORDS * 4:
        raise ValueError("full-flash image is too small for the vector table")
    if lcrp1.APP_BASE + len(image) > FULL_FLASH_PACKAGE_END:
        raise ValueError("full-flash image exceeds the packable 0x08010000 boundary")
    vectors = list(struct.unpack_from(f"<{VECTOR_WORDS}I", image, 0))
    if vectors[0] != MSP_TOP or (vectors[1] & 1) == 0:
        raise ValueError("invalid full-flash vector table")
    for slot, vector in enumerate(vectors):
        if slot == 0:
            continue
        if vector == 0:
            if slot < 16:
                continue
            raise ValueError(f"full-flash external vector slot {slot} is zero")
        if (vector & 1) == 0 or not (lcrp1.APP_BASE + VECTOR_WORDS * 4
                                     <= (vector & ~1) < lcrp1.APP_BASE + len(image)):
            raise ValueError(f"invalid full-flash vector in slot {slot}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="original stock v1.2.0 firmware BIN or ZIP")
    parser.add_argument("firmware", type=Path, help="OpenLCR raw firmware BIN")
    parser.add_argument("--output", type=Path, help="write the packaged USB carrier here")
    parser.add_argument("--port", help="serial port for an explicit transfer")
    parser.add_argument("--confirm-test-device", action="store_true",
                        help="confirm the attached tester may be flashed")
    parser.add_argument("--full-flash", action="store_true",
                        help="package/transfer the experimental full-flash build")
    args = parser.parse_args()
    stock = lcrp1.read_firmware(args.stock).data
    image = args.firmware.read_bytes()

    if args.full_flash:
        variant = FULL_FLASH_SHA256.get(sha256(image))
        if variant is None:
            parser.error("expected a reviewed experimental full-flash build")
        try:
            _validate_full_flash_layout(image)
        except ValueError as exc:
            parser.error(str(exc))
        packaged = image + stock[len(image):]
        blocks = lcrp1.wire_plan(packaged)
        stock_blocks = lcrp1.wire_plan(stock)
        if len(blocks) > len(stock_blocks):
            parser.error("full-flash image requires more USB packets than the device update window")
        if args.output:
            write_exclusive(args.output, packaged)
        print(f"{variant} full-flash USB image {sha256(packaged)}", flush=True)
        print(f"{len(blocks)} packets. Experimental full-flash final packet replaces the stock calibration page."
              + ("" if args.port else " No upload performed."), flush=True)
    else:
        variant = FIRMWARE_SHA256.get(sha256(image))
        if variant is None:
            parser.error("expected a reviewed OpenLCR firmware build")
        packaged = image + stock[len(image):]
        blocks = lcrp1.wire_plan(packaged)
        stock_blocks = lcrp1.wire_plan(stock)
        protected = (CALIBRATION_PAGE_START - lcrp1.APP_BASE) // lcrp1.BLOCK_SIZE
        if len(blocks) != len(stock_blocks) or blocks[protected:] != stock_blocks[protected:]:
            parser.error("protected USB packet differs from stock")
        if args.output:
            write_exclusive(args.output, packaged)
        print(f"{variant} USB image {sha256(packaged)}", flush=True)
        print(f"{len(blocks)} packets. Protected final packet matches stock.", flush=True)

    if not args.port:
        return 0
    if not args.confirm_test_device:
        parser.error("test-device confirmation is required for transfer")
    port = lcrp1.choose_port(args.port)
    if (port.vendor, port.product) != ("1a86", "7523") or lcrp1.choose_port(args.port) != port:
        parser.error("the selected USB bridge differs from the reviewed target")
    profile = "full-flash " if args.full_flash else ""
    print(f"Starting {profile}transfer on {port.path}.", flush=True)
    try:
        response = lcrp1.transfer(port.path, blocks)
    except (OSError, lcrp1.UpdaterError, KeyboardInterrupt) as exc:
        print(f"Transfer interrupted. Inspect the tester before any retry. {exc}", file=sys.stderr)
        return 2
    print(f"Bootloader acknowledgement {response.hex(' ')}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

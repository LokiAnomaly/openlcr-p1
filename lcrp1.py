#!/usr/bin/env python3
"""Unofficial Linux FNIRSI LCR-P1 firmware updater, v0.1.0.
No third-party packages required. Linux-only, Python >= 3.9.
"""
from __future__ import annotations

import argparse
import array
import errno
import fcntl
import hashlib
import logging
import os
from pathlib import Path
import select
import stat
import struct
import sys
import termios
import time
import zipfile
from dataclasses import dataclass
from typing import Callable, Iterator

VERSION = "0.1.0"
START = bytes.fromhex("ac 55 02 03")
END = bytes.fromhex("78 56 34 12")
BLOCK_SIZE = 512
BAUD = 115200
ACK_TIMEOUT = 20.0
APP_BASE = 0x08001800  # inferred from vector table, not a wire address
FW_NAME = "APP_LCR-P1-EN_V1.2.0_261111.bin"
FW_LEN = 59324
FW_SHA = "84efc69d3cf84687c3fcbd38972e70fff08b5520bcab25283a3c492099205024"
LOG = logging.getLogger("lcrp1")


class UpdaterError(Exception):
    pass


@dataclass(frozen=True)
class Firmware:
    name: str
    data: bytes

    @property
    def sha256(self) -> str:
        return hashlib.sha256(self.data).hexdigest()


def read_firmware(path: Path) -> Firmware:
    """Read only the exact known firmware from BIN or official ZIP; no extraction."""
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            members = [x for x in z.infolist()
                       if not x.is_dir() and Path(x.filename).suffix.lower() == ".bin"]
            if len(members) != 1:
                raise UpdaterError("ZIP must contain exactly one .bin firmware file.")
            m = members[0]
            if m.file_size != FW_LEN:
                raise UpdaterError(f"Unexpected firmware length: {m.file_size} bytes.")
            with z.open(m) as stream:
                data = stream.read(FW_LEN + 1)
            name = Path(m.filename).name
    elif path.suffix.lower() == ".bin":
        with path.open("rb") as stream:
            data = stream.read(FW_LEN + 1)
        name = path.name
    else:
        raise UpdaterError("Select the original firmware .zip or extracted .bin.")
    fw = Firmware(name, data)
    if len(data) != FW_LEN or fw.sha256 != FW_SHA:
        raise UpdaterError("Firmware refused: not the exact analyzed English LCR-P1 v1.2.0 image "
                           f"(read {len(data)} bytes, SHA-256 {fw.sha256}).")
    sp, reset = struct.unpack_from("<II", data)
    if not (0x20000000 <= sp < 0x20010000 and sp % 4 == 0
            and reset & 1 and APP_BASE <= reset - 1 < APP_BASE + len(data)):
        raise UpdaterError("Invalid Cortex-M vector table.")
    return fw


def frames(data: bytes) -> Iterator[bytes]:
    """Vendor algorithm: put END at final 4 bytes BEFORE copying firmware."""
    if not data:
        raise ValueError("Empty firmware.")
    for i in range(0, len(data), BLOCK_SIZE):
        chunk = data[i:i+BLOCK_SIZE]
        block = bytearray(b"\xff" * BLOCK_SIZE)
        block[-4:] = END
        block[:len(chunk)] = chunk
        yield bytes(block)
    if len(data) % BLOCK_SIZE in (0, 509, 510, 511):
        yield b"\xff" * (BLOCK_SIZE - 4) + END


def wire_plan(data: bytes) -> tuple[bytes, ...]:
    blocks = tuple(frames(data))
    if any(b.endswith(END) for b in blocks[:-1]):
        raise UpdaterError("Early end-marker collision; refusing transfer.")
    if not blocks[-1].endswith(END):
        raise UpdaterError("Internal error: missing end marker.")
    return blocks


def ack_matches(response: bytes) -> bool:
    # The Windows tool decodes ASCII and tests zero-based indices 1 and 2 only.
    # Byte 0 and all trailing bytes are not checked by that implementation.
    return len(response) >= 3 and response[1:3] == b"\x55\x03"


@dataclass(frozen=True)
class Port:
    path: Path
    vendor: str
    product: str
    driver: str
    description: str

    @property
    def candidate(self) -> bool:
        return self.vendor.lower() == "1a86" and self.driver in ("ch341", "ch341-uart")


def read_text(p: Path) -> str:
    try:
        return p.read_text(errors="replace").strip()
    except OSError:
        return ""


def discover_ports() -> list[Port]:
    result = []
    for entry in sorted(Path("/sys/class/tty").glob("ttyUSB*")):
        dev = (entry / "device").resolve()
        vendor = product = driver = desc = ""
        for parent in (dev, *dev.parents):
            link = parent / "driver"
            if link.is_symlink() and link.resolve().name in ("ch341", "ch341-uart"):
                driver = link.resolve().name
            if (parent / "idVendor").is_file() and (parent / "idProduct").is_file():
                vendor = read_text(parent / "idVendor")
                product = read_text(parent / "idProduct")
                desc = read_text(parent / "product")
                break
        node = Path("/dev") / entry.name
        if node.exists():
            result.append(Port(node, vendor, product, driver, desc))
    return result


def choose_port(requested: str | None) -> Port:
    ports = [p for p in discover_ports() if p.candidate]
    if requested:
        path = Path(requested).resolve()
        matches = [p for p in ports if p.path.resolve() == path]
        if len(matches) != 1:
            raise UpdaterError(f"{requested} is not a detected WCH CH341-family USB serial port. "
                               "Run 'list' and check the cable/driver.")
        return matches[0]
    if len(ports) != 1:
        raise UpdaterError(f"Found {len(ports)} CH341 candidates; use 'list' and specify --port.")
    return ports[0]


class LinuxSerial:
    """Minimal blocking-style serial transport using Linux termios/select."""
    def __init__(self, path: Path):
        self.path = path
        self.fd: int | None = None

    def __enter__(self) -> LinuxSerial:
        self.fd = os.open(self.path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK | os.O_CLOEXEC)
        try:
            if not stat.S_ISCHR(os.fstat(self.fd).st_mode):
                raise UpdaterError("Port is not a character device.")
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
            attrs = termios.tcgetattr(self.fd)
            # Raw 8N1; no software/hardware flow control or HUPCL.
            attrs[0] = 0
            attrs[1] = 0
            attrs[2] = termios.CLOCAL | termios.CREAD | termios.CS8 | termios.B115200
            attrs[3] = 0
            attrs[4] = attrs[5] = termios.B115200
            attrs[6][termios.VMIN] = 0
            attrs[6][termios.VTIME] = 0
            termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
            # .NET SerialPort defaults DTR/RTS to disabled.
            # Opening USB serial can briefly change modem control lines anyway.
            fcntl.ioctl(self.fd, termios.TIOCMBIC,
                        array.array("i", [termios.TIOCM_DTR | termios.TIOCM_RTS]))
            termios.tcflush(self.fd, termios.TCIOFLUSH)
            return self
        except BaseException:
            self.close()
            raise

    def close(self):
        if self.fd is not None:
            fd, self.fd = self.fd, None
            try:
                fcntl.ioctl(fd, termios.TIOCNXCL)
            except OSError:
                pass
            finally:
                os.close(fd)

    def __exit__(self, typ, val, tb):
        self.close()

    def write(self, data: bytes, timeout: float = 10.0):
        deadline = time.monotonic() + timeout
        view = memoryview(data)
        while view:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([], [self.fd], [], remaining)[1]:
                raise UpdaterError("Serial write timed out.")
            try:
                n = os.write(self.fd, view)
            except BlockingIOError:
                continue
            if n <= 0:
                raise UpdaterError("Serial port closed during write.")
            view = view[n:]

    def drain(self):
        termios.tcdrain(self.fd)

    def read(self, size: int, timeout: float) -> bytes:
        if not select.select([self.fd], [], [], max(0, timeout))[0]:
            return b""
        try:
            data = os.read(self.fd, size)
        except BlockingIOError:
            return b""
        if not data:
            # With VMIN=0, an empty read may also mean no bytes arrived.
            # Prevent a busy loop on a disconnected port.
            time.sleep(0.01)
        return data


def wait_ack(serial, timeout: float = ACK_TIMEOUT) -> bytes:
    """Accumulate potentially fragmented replies; never scan arbitrarily for ACK."""
    deadline = time.monotonic() + timeout
    result = bytearray()
    while len(result) < 3:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            break
        result.extend(serial.read(64, min(remaining, 0.25)))
    if not ack_matches(result):
        detail = bytes(result).hex(" ") or "no bytes"
        raise UpdaterError(f"No valid final acknowledgement ({detail}). "
                           "Firmware may have been written; verify on device before retrying.")
    return bytes(result)


def transfer(path: Path, blocks: tuple[bytes, ...],
             serial_factory: Callable = LinuxSerial,
             delay: Callable[[float], None] = time.sleep,
             progress: Callable[[int, int], None] | None = None,
             ack_timeout: float = ACK_TIMEOUT) -> bytes:
    """Send exactly the observed start/close/10 ms/reopen/block protocol."""
    LOG.debug("Opening serial for start command: %s", path)
    with serial_factory(path) as serial:
        serial.write(START)
        serial.drain()
        # Allow the 4 bytes to leave the USB bridge before closing the port.
        delay(0.002)
    delay(0.010)
    LOG.debug("Reopening serial for %s data blocks", len(blocks))
    with serial_factory(path) as serial:
        for i, block in enumerate(blocks, 1):
            serial.write(block)
            if progress:
                progress(i, len(blocks))
        serial.drain()
        LOG.debug("Output drained; waiting for final ACK")
        return wait_ack(serial, ack_timeout)


def describe(fw: Firmware, blocks: tuple[bytes, ...]):
    sp, reset = struct.unpack_from("<II", fw.data)
    print(f"Firmware : {fw.name}\nVersion  : LCR-P1 EN v1.2.0 (known image)\n"
          f"Bytes    : {len(fw.data):,}\nSHA-256  : {fw.sha256}\n"
          f"Vectors  : SP=0x{sp:08x}, reset=0x{reset:08x}\n"
          f"Protocol : {BAUD} 8N1; start={START.hex(' ')}\n"
          f"Transfer : {len(blocks)} x {BLOCK_SIZE} = {len(blocks)*BLOCK_SIZE:,} bytes\n"
          f"Padding  : {len(blocks)*BLOCK_SIZE-len(fw.data)-4} x FF + 4-byte end marker\n"
          f"Wire time: >= {(len(START)+len(blocks)*BLOCK_SIZE)*10/BAUD:.2f} s (excludes device work)")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Unofficial Linux FNIRSI LCR-P1 firmware updater")
    parser.add_argument("--version", action="version", version=VERSION)
    parser.add_argument("--verbose", action="store_true", help="Enable debug logging")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("list", help="List USB serial ports without opening them")
    check = sub.add_parser("inspect", help="Validate firmware and show protocol plan; no USB I/O")
    check.add_argument("firmware", type=Path)
    flash = sub.add_parser("flash", help="Explicitly flash a known LCR-P1 image")
    flash.add_argument("firmware", type=Path)
    flash.add_argument("--port", help="E.g. /dev/ttyUSB0 (optional if one CH341)")
    flash.add_argument("--dry-run", action="store_true", help="Validate and plan only; never open a port")
    args = parser.parse_args(argv)
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(levelname)s: %(message)s")
    update_started = False
    try:
        if args.command == "list":
            ports = discover_ports()
            if not ports:
                print("No /dev/ttyUSB* devices detected. Connect the tester in upgrade mode.")
            for p in ports:
                print(f"{p.path}  {p.vendor or '????'}:{p.product or '????'}  "
                      f"{p.driver or 'other'}  {p.description}  "
                      f"{'[CH341 candidate; NOT model identification]' if p.candidate else ''}")
            return 0
        fw = read_firmware(args.firmware)
        blocks = wire_plan(fw.data)
        describe(fw, blocks)
        if args.command == "inspect" or args.dry_run:
            print("DRY RUN — no serial port opened, no bytes sent.")
            return 0
        port = choose_port(args.port)
        print(f"\nSelected port: {port.path} ({port.vendor}:{port.product}, {port.driver})")
        print("WARNING: CH341 is a generic bridge; it cannot identify the tester model.\n"
              "Experimental updater, not tested on physical LCR-P1 hardware.\n"
              "Confirm that only the LCR-P1 is connected, it is in upgrade mode,\n"
              "battery charged and USB data cable stable. Remove test components.\n"
              "The start command may erase/write flash. Do not disconnect once started.")
        if not sys.stdin.isatty():
            raise UpdaterError("Interactive terminal required for flash confirmation.")
        if input("Type FLASH LCR-P1 to continue: ").strip() != "FLASH LCR-P1":
            print("Cancelled; nothing sent.")
            return 1
        # Re-discover immediately after confirmation in case a port was unplugged.
        if choose_port(str(port.path)) != port:
            raise UpdaterError("Port changed after confirmation.")
        update_started = True

        def progress(i, n):
            print(f"\rQueued firmware: {i:3}/{n} blocks ({i*100/n:5.1f}%)",
                  end="", flush=True)
        response = transfer(port.path, blocks, progress=progress)
        print(f"\nBootloader acknowledgement: {response.hex(' ')}")
        print("Accepted by bootloader according to vendor ACK rule. "
              "Wait for restart, then check v1.2.0 on the tester. "
              "No independent flash read-back is available.")
        return 0
    except (UpdaterError, OSError, zipfile.BadZipFile, ValueError, EOFError) as exc:
        print(f"\nERROR: {exc}", file=sys.stderr)
        if isinstance(exc, PermissionError):
            print("Check ls -l /dev/ttyUSB* and your dialout group; do not use chmod 777.",
                  file=sys.stderr)
        if update_started:
            print("Transfer may have started. Do not immediately power-cycle or retry; "
                  "wait and inspect the tester state.", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("\nInterrupted. " + ("Flash state unknown; inspect the device before retrying."
                                     if update_started else "No flash started."), file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())

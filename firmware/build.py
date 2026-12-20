#!/usr/bin/env python3
"""Build the OpenLCR-P1 Cortex-M0 C firmware with Clang + LLD."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

BASE = 0x08001800
MSP_TOP = 0x200018C8
SAFE_CAL_PAGE = 0x0800FC00
PROTECTED_PAGE = 0x0800FE00
FULL_FLASH_END = 0x08010000
VECTOR_WORDS = 48
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
C_DIR = HERE / "c"
SRC_DIR = C_DIR / "src"
INCLUDE_DIR = C_DIR / "include"
LD_SCRIPT = C_DIR / "lcrp1.ld"
FULL_FLASH_LD_SCRIPT = C_DIR / "lcrp1_full.ld"


def _candidate_xilinx():
    xilinx = Path.home() / "Xilinx" / "2025.2"
    bin_dir = xilinx / "lnx64" / "tools" / "clang-16" / "bin"
    return bin_dir / "clang", bin_dir / "ld.lld", xilinx / "Vivado" / "lib" / "lnx64.o"


def find_toolchain(ld_script=None):
    """Return (clang_path, lld_path, extra_env). Supports env overrides and
    the locally installed Xilinx Clang 16/LLD fallback."""
    ld_script = Path(ld_script) if ld_script is not None else LD_SCRIPT
    x_clang, x_lld, x_lib = _candidate_xilinx()
    env_clang = os.environ.get("OPENLCR_CLANG")
    env_lld = os.environ.get("OPENLCR_LLD")

    clang = Path(env_clang) if env_clang else None
    if clang is None:
        which = shutil.which("clang")
        if which:
            clang = Path(which)
    if clang is None and x_clang.is_file():
        clang = x_clang

    lld = Path(env_lld) if env_lld else None
    if lld is None:
        which = shutil.which("ld.lld")
        if which:
            lld = Path(which)
    if lld is None and clang is not None:
        sibling = clang.with_name("ld.lld")
        if sibling.is_file():
            lld = sibling
    if lld is None and x_lld.is_file():
        lld = x_lld

    if clang is None or not clang.is_file():
        raise RuntimeError("Clang not found; set OPENLCR_CLANG or install Clang")
    if lld is None or not lld.is_file():
        raise RuntimeError("ld.lld not found; set OPENLCR_LLD or install LLD")
    if not ld_script.is_file():
        raise RuntimeError(f"linker script missing: {ld_script}")

    env = os.environ.copy()
    path_parts = [str(clang.parent), str(lld.parent)]
    if env.get("PATH"):
        path_parts.append(env["PATH"])
    env["PATH"] = os.pathsep.join(path_parts)

    # Xilinx's sibling LLVM binaries need its bundled Boost/SQLite libraries.
    if x_lib.is_dir() and (clang == x_clang or lld == x_lld):
        ld_paths = [str(x_lib)]
        if env.get("LD_LIBRARY_PATH"):
            ld_paths.append(env["LD_LIBRARY_PATH"])
        env["LD_LIBRARY_PATH"] = os.pathsep.join(ld_paths)
    return clang, lld, env


def include_dirs():
    dirs = [INCLUDE_DIR]
    dirs.extend(sorted(p for p in INCLUDE_DIR.rglob("*") if p.is_dir()))
    return dirs


def src_files():
    # Sort by basename so moving a source between domain folders does not
    # change link order or the byte-identical firmware image.
    files = sorted(SRC_DIR.rglob("*.c"), key=lambda p: p.name)
    if not files:
        raise RuntimeError(f"no C sources found under {SRC_DIR}")
    return files


def build(directory, verbose=False, build_date=None, full_flash=False):
    ld_script = FULL_FLASH_LD_SCRIPT if full_flash else LD_SCRIPT
    clang, lld, env = find_toolchain(ld_script)
    directory.mkdir(parents=True, exist_ok=True)
    compile_flags = [
        "--target=thumbv6m-none-eabi",
        "-mcpu=cortex-m0",
        "-mthumb",
        "-std=c11",
        "-g0",
        "-ffreestanding",
        "-fno-builtin",
        "-fno-ident",
        "-fno-asynchronous-unwind-tables",
        "-fno-unwind-tables",
        "-ffunction-sections",
        "-fdata-sections",
        "-Wall",
        "-Wextra",
        "-Werror",
        *[f"-I{d}" for d in include_dirs()],
    ]
    if build_date:
        compile_flags.append(f'-DOPENLCR_BUILD_DATE="{build_date}"')
    if full_flash:
        compile_flags.append("-DOPENLCR_FULL_FLASH=1")
    link_common = [
        "--target=thumbv6m-none-eabi",
        "-mcpu=cortex-m0",
        "-mthumb",
        "-nostdlib",
        "-fuse-ld=lld",
        f"--ld-path={lld}",
        f"-Wl,-T,{ld_script}",
        "-Wl,--gc-sections",
        "-Wl,--build-id=none",
        "-Wl,--fatal-warnings",
    ]

    with tempfile.TemporaryDirectory(prefix="openlcr-c-") as tmp:
        tmpdir = Path(tmp)
        objects = []
        # Keep cycle/timing-sensitive acquisition and display drivers at -Os;
        # compress UI/logic modules with -Oz to keep flash usage under budget.
        oz_files = {"render.c", "menu.c", "manual.c", "main.c", "i18n.c",
                    "ir.c", "ir_decode.c", "nec_decode.c", "dht.c",
                    "dht_decode.c", "settings.c", "storage.c", "math.c",
                    "inputs.c", "runtime.c", "ui_assets.c", "inductance_tables.c"}
        for source in src_files():
            obj = tmpdir / (source.stem + ".o")
            opt = "-Oz" if source.name in oz_files else "-Os"
            cmd = [str(clang), *compile_flags, opt, "-c", str(source), "-o", str(obj)]
            if verbose:
                print(" ".join(cmd))
            subprocess.run(cmd, check=True, env=env)
            objects.append(obj)

        elf_path = directory / "openlcr.elf"
        map_path = directory / "openlcr.map"
        raw_path = directory / "openlcr.bin"
        link_elf = [
            str(clang), *link_common,
            f"-Wl,-Map,{map_path}",
            *[str(obj) for obj in objects],
            "-o", str(elf_path),
        ]
        if verbose:
            print(" ".join(link_elf))
        subprocess.run(link_elf, check=True, env=env)

        raw_tmp = tmpdir / "openlcr.bin"
        link_raw = [
            str(clang), *link_common,
            "-Wl,--oformat=binary",
            *[str(obj) for obj in objects],
            "-o", str(raw_tmp),
        ]
        subprocess.run(link_raw, check=True, env=env)
        raw = raw_tmp.read_bytes()

    limit = FULL_FLASH_END if full_flash else SAFE_CAL_PAGE
    if len(raw) < VECTOR_WORDS * 4 or BASE + len(raw) > limit:
        if full_flash:
            raise ValueError("firmware overlaps or leaves no room before full-flash end 0x08010000")
        raise ValueError("firmware overlaps or leaves no room before safe calibration page")
    vectors = list(struct.unpack_from(f"<{VECTOR_WORDS}I", raw, 0))
    if vectors[0] != MSP_TOP:
        raise ValueError(f"unexpected initial SP 0x{vectors[0]:08X}")
    if (vectors[1] & 1) == 0:
        raise ValueError("reset vector is not a Thumb address")
    for slot, vector in enumerate(vectors):
        if slot == 0:
            continue
        if vector == 0:
            if slot < 16:
                continue
            raise ValueError(f"external vector slot {slot} is zero")
        if (vector & 1) == 0 or not (BASE + VECTOR_WORDS * 4 <= (vector & ~1) < BASE + len(raw)):
            raise ValueError(f"invalid vector in slot {slot}: 0x{vector:08X}")

    elf = elf_path.read_bytes()
    if not elf.startswith(b"\x7fELF\x01\x01\x01"):
        raise ValueError("linked output is not an ELF32 little-endian file")
    e_type, e_machine, _, e_entry = struct.unpack_from("<HHII", elf, 16)
    if (e_type, e_machine) != (2, 40) or e_entry != vectors[1]:
        raise ValueError("ELF header/entry does not match raw vector table")

    raw_path.write_bytes(raw)
    digest = hashlib.sha256(raw).hexdigest()
    profile = "full-flash experimental " if full_flash else ""
    print(f"Built OpenLCR firmware ({profile}{len(raw)} bytes at 0x{BASE:08X}, reset 0x{vectors[1]:08X}, SHA-256 {digest})")
    if verbose:
        print(f"clang={clang} lld={lld} ld_script={ld_script}")
    return raw, elf_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", default=None)
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--full-flash", action="store_true",
                        help="experimental build using 0x08001800-0x08010000 with persistence disabled")
    args = parser.parse_args()
    directory = args.directory
    if directory is None:
        directory = Path("artifacts/v29-full") if args.full_flash else Path("artifacts/v29")
    build(directory, verbose=args.verbose, full_flash=args.full_flash)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        raise SystemExit(1)

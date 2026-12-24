#!/usr/bin/env python3
"""Build a standalone OpenLCR Flasher GUI executable with PyInstaller."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
GUI_SCRIPT = ROOT / "tools" / "flasher_gui.py"
STOCK_BASELINE = ROOT / "APP_LCR-P1-EN_V1.2.0_261111.bin"
APP_NAME = "openlcr-flasher"


def build(output_dir: Path) -> Path:
    if not GUI_SCRIPT.is_file():
        raise RuntimeError(f"GUI script missing: {GUI_SCRIPT}")
    if not STOCK_BASELINE.is_file():
        raise RuntimeError(f"stock carrier baseline missing: {STOCK_BASELINE}")
    output_dir = Path(output_dir).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    spec_dir = output_dir / "spec"
    work_dir = output_dir / "build"
    spec_dir.mkdir(parents=True, exist_ok=True)
    work_dir.mkdir(parents=True, exist_ok=True)

    command = [
        sys.executable,
        "-m",
        "PyInstaller",
        "--noconfirm",
        "--clean",
        "--onefile",
        "--windowed",
        "--name",
        APP_NAME,
        "--distpath",
        str(output_dir),
        "--workpath",
        str(work_dir),
        "--specpath",
        str(spec_dir),
        "--paths",
        str(ROOT),
        "--add-data",
        f"{STOCK_BASELINE}{os.pathsep}.",
        str(GUI_SCRIPT),
    ]
    subprocess.run(command, cwd=ROOT, check=True)
    executable = output_dir / (APP_NAME + (".exe" if os.name == "nt" else ""))
    if not executable.is_file():
        raise RuntimeError(f"PyInstaller did not produce {executable}")
    return executable


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path("dist/flasher"),
        help="directory for the built executable (default: dist/flasher)",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="run the built executable's bundled-resource self-test",
    )
    args = parser.parse_args(argv)
    try:
        executable = build(args.output_dir)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print(f"Built {executable}")
    if args.self_test:
        subprocess.run([str(executable), "--self-test"], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

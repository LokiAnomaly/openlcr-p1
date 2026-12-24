#!/usr/bin/env python3
"""Lightweight cross-platform GUI flasher for the FNIRSI LCR-P1.

It reuses the same image validation, stock carrier baseline, CH341 discovery
and explicit-confirmation transfer logic as ``tools/openlcr.py``.
"""
from __future__ import annotations

import argparse
import queue
import sys
import threading
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools import __version__, flasher
from tools.openlcr import carrier_info_lines, image_info_lines

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except ImportError:  # pragma: no cover - depends on the Python/Tk package
    tk = None
    filedialog = None
    messagebox = None
    ttk = None

APP_TITLE = "OpenLCR Flasher"
POLL_MS = 50


def load_flash_plan(
    image_path: Path, stock_path: Path | None = None
) -> tuple[flasher.Image, flasher.Carrier]:
    """Validate an image and build the carrier exactly like the CLI."""
    image = flasher.load_image(Path(image_path))
    carrier = flasher.load_carrier(image, Path(stock_path) if stock_path else None)
    return image, carrier


def format_image_plan(image: flasher.Image, carrier: flasher.Carrier) -> str:
    return "\n".join([
        *image_info_lines(image),
        *carrier_info_lines(carrier),
    ])


def describe_port(port: flasher.Port) -> str:
    driver = port.driver or "unknown-driver"
    description = port.description or "USB serial"
    return (
        f"{port.path}  ({port.vendor or '????'}:{port.product or '????'}, "
        f"{driver} - {description})"
    )


def port_validation_error(port: flasher.Port) -> str | None:
    try:
        flasher.validate_flash_port(port)
    except flasher.UpdaterError as exc:
        return str(exc)
    return None


def _emit(text: str, *, error: bool = False) -> None:
    # PyInstaller windowed executables on Windows have no attached console
    # streams; keep CLI helpers safe in that mode.
    stream = sys.stderr if error else sys.stdout
    if stream is not None:
        try:
            print(text, file=stream)
        except OSError:
            pass


def self_test() -> int:
    """Verify bundled resources without opening a GUI or serial port."""
    try:
        image, carrier = load_flash_plan(flasher.DEFAULT_STOCK)
    except Exception as exc:
        _emit(f"{APP_TITLE} {__version__}: self-test failed: {exc}", error=True)
        return 1
    _emit(f"{APP_TITLE} {__version__}: self-test OK")
    _emit(format_image_plan(image, carrier))
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="openlcr-flasher",
        description="Lightweight GUI flasher for the FNIRSI LCR-P1.",
    )
    parser.add_argument(
        "image", nargs="?", type=Path,
        help="optional firmware image to load at startup",
    )
    parser.add_argument(
        "--version", action="store_true",
        help="print the tooling version and exit",
    )
    parser.add_argument(
        "--self-test", action="store_true",
        help="verify the bundled stock baseline and exit",
    )
    return parser


if tk is not None:
    class FlasherApp(tk.Tk):
        def __init__(self, initial_image: Path | None = None):
            super().__init__()
            self.title(f"{APP_TITLE} {__version__}")
            self.geometry("900x760")
            self.minsize(760, 640)

            self._queue: queue.Queue[tuple] = queue.Queue()
            self._ports: list[flasher.Port] = []
            self._port_labels: dict[str, flasher.Port] = {}
            self._port_error: str | None = None
            self._selected_port: flasher.Port | None = None
            self._image: flasher.Image | None = None
            self._carrier: flasher.Carrier | None = None
            self._busy = False
            self._poll_job: str | None = None
            self._confirm = tk.BooleanVar(value=False)
            self._status = tk.StringVar(value="Select a firmware image and CH341 port.")
            self._port_status = tk.StringVar(value="")

            self._build_ui()
            self.refresh_ports()
            if initial_image is not None:
                self.load_image(initial_image)
            self.protocol("WM_DELETE_WINDOW", self._on_close)
            self._poll_job = self.after(POLL_MS, self._poll_queue)

        # -------------------------------------------------------------- layout
        def _build_ui(self) -> None:
            outer = ttk.Frame(self, padding=14)
            outer.pack(fill="both", expand=True)
            outer.grid_columnconfigure(0, weight=1)
            outer.grid_rowconfigure(1, weight=1)
            self._wrap_labels: list[ttk.Label] = []

            def reflow(event) -> None:
                width = max(300, event.width - 30)
                for widget in self._wrap_labels:
                    widget.configure(wraplength=width)

            outer.bind("<Configure>", reflow, add="+")

            self._warning = ttk.Label(
                outer,
                text=(
                    "Flashing replaces the tester firmware. Every flash erases "
                    "calibration and settings. The CH341 USB bridge is generic: "
                    "confirm the exact port and that only the LCR-P1 is connected "
                    "in upgrade mode. Do not disconnect USB during the transfer."
                ),
                justify="left",
            )
            self._warning.grid(row=0, column=0, sticky="ew")
            self._wrap_labels.append(self._warning)

            image_frame = ttk.LabelFrame(
                outer, text="1. Firmware image", padding=(10, 8)
            )
            image_frame.grid(row=1, column=0, sticky="nsew", pady=(12, 0))
            image_row = ttk.Frame(image_frame)
            image_row.pack(fill="x")
            self.image_var = tk.StringVar(value="No image selected")
            self.image_entry = ttk.Entry(
                image_row, textvariable=self.image_var, state="readonly"
            )
            self.image_entry.pack(side="left", fill="x", expand=True)
            self.browse_btn = ttk.Button(
                image_row, text="Browse...", command=self.browse_image
            )
            self.browse_btn.pack(side="left", padx=(8, 0))

            info_holder = ttk.Frame(image_frame)
            info_holder.pack(fill="both", expand=True, pady=(8, 0))
            self.info_text = tk.Text(
                info_holder,
                height=8,
                wrap="word",
                font="TkFixedFont",
                state="disabled",
                relief="flat",
                borderwidth=1,
                highlightthickness=0,
            )
            info_scroll = ttk.Scrollbar(
                info_holder, orient="vertical", command=self.info_text.yview
            )
            self.info_text.configure(yscrollcommand=info_scroll.set)
            self.info_text.pack(side="left", fill="both", expand=True)
            info_scroll.pack(side="right", fill="y")
            self._set_info(
                "No image selected.\n\n"
                "Choose an OpenLCR raw firmware .bin, the original stock "
                "recovery .bin, or the official stock .zip update image."
            )

            port_frame = ttk.LabelFrame(
                outer, text="2. Tester port (upgrade mode)", padding=(10, 8)
            )
            port_frame.grid(row=2, column=0, sticky="ew", pady=(12, 0))
            port_instruction = ttk.Label(
                port_frame,
                text=(
                    "Power the tester off, hold ZENER/MODE, press TEST, connect USB, "
                    "then release the buttons. Select the detected CH341 port."
                ),
                justify="left",
            )
            port_instruction.pack(fill="x")
            self._wrap_labels.append(port_instruction)
            port_row = ttk.Frame(port_frame)
            port_row.pack(fill="x", pady=(8, 0))
            ttk.Label(port_row, text="Port:").pack(side="left")
            self.port_combo = ttk.Combobox(
                port_row, state="readonly", width=56
            )
            self.port_combo.pack(side="left", fill="x", expand=True, padx=(8, 8))
            self.port_combo.bind("<<ComboboxSelected>>", self._on_port_selected)
            self.refresh_btn = ttk.Button(
                port_row, text="Refresh", command=self.refresh_ports
            )
            self.refresh_btn.pack(side="left")
            self._port_status_label = ttk.Label(
                port_frame, textvariable=self._port_status, justify="left"
            )
            self._port_status_label.pack(fill="x", pady=(6, 0))
            self._wrap_labels.append(self._port_status_label)

            self.confirm_check = ttk.Checkbutton(
                outer,
                text=(
                    "I confirm this is an FNIRSI LCR-P1 in upgrade mode and I "
                    "accept the flashing risks."
                ),
                variable=self._confirm,
                command=self._update_controls,
            )
            self.confirm_check.grid(row=3, column=0, sticky="w", pady=(12, 0))

            action_row = ttk.Frame(outer)
            action_row.grid(row=4, column=0, sticky="ew", pady=(14, 0))
            self.flash_btn = ttk.Button(
                action_row, text="Flash firmware", command=self.start_flash
            )
            self.flash_btn.pack(side="left")
            self.close_btn = ttk.Button(
                action_row, text="Close", command=self._on_close
            )
            self.close_btn.pack(side="right")

            self.progress = ttk.Progressbar(
                outer, mode="determinate", maximum=1, value=0
            )
            self.progress.grid(row=5, column=0, sticky="ew", pady=(12, 4))
            self._status_label = ttk.Label(
                outer, textvariable=self._status, justify="left"
            )
            self._status_label.grid(row=6, column=0, sticky="ew", pady=(0, 2))
            self._wrap_labels.append(self._status_label)
            self._update_controls()

        # ------------------------------------------------------------- image/UI
        def _set_info(self, text: str) -> None:
            self.info_text.configure(state="normal")
            self.info_text.delete("1.0", "end")
            self.info_text.insert("1.0", text)
            self.info_text.configure(state="disabled")

        def browse_image(self) -> None:
            if self._busy:
                return
            filename = filedialog.askopenfilename(
                parent=self,
                title="Select firmware image",
                filetypes=[
                    ("Firmware images", "*.bin *.zip"),
                    ("All files", "*.*"),
                ],
            )
            if filename:
                self.load_image(Path(filename))

        def load_image(self, path: Path) -> bool:
            path = Path(path)
            try:
                image, carrier = load_flash_plan(path)
            except Exception as exc:
                self._image = None
                self._carrier = None
                self.image_var.set(str(path))
                self._set_info(f"Image rejected:\n\n{exc}")
                self._status.set("Image validation failed.")
                self._update_controls()
                messagebox.showerror("Invalid firmware image", str(exc), parent=self)
                return False
            self._image = image
            self._carrier = carrier
            self.image_var.set(str(path))
            self._set_info(
                format_image_plan(image, carrier)
                + "\n\nImage validated locally; no serial port was opened."
            )
            self.progress.configure(maximum=max(1, len(carrier.blocks)), value=0)
            self._status.set(
                "Image validated. Select a CH341 port and confirm before flashing."
            )
            self._update_controls()
            return True

        # ------------------------------------------------------------ port list
        def refresh_ports(self) -> None:
            previous = str(self._selected_port.path) if self._selected_port else None
            self._port_error = None
            try:
                found = flasher.discover_ports()
            except OSError as exc:
                found = []
                self._port_error = str(exc)
            ports = [port for port in found if port.candidate]
            self._ports = ports
            self._port_labels = {}
            labels = []
            for port in ports:
                label = describe_port(port)
                self._port_labels[label] = port
                labels.append(label)
            self.port_combo["values"] = labels
            selected_label = next(
                (
                    label
                    for label, port in self._port_labels.items()
                    if str(port.path) == previous
                ),
                None,
            )
            if selected_label is None and len(labels) == 1:
                selected_label = labels[0]
            if selected_label is not None:
                self.port_combo.set(selected_label)
                self._selected_port = self._port_labels[selected_label]
            else:
                self.port_combo.set("")
                self._selected_port = None
            self._update_port_status()
            self._update_controls()

        def _on_port_selected(self, _event=None) -> None:
            label = self.port_combo.get()
            self._selected_port = self._port_labels.get(label)
            self._update_port_status()
            self._update_controls()

        def _update_port_status(self) -> None:
            if self._port_error is not None:
                self._port_status.set(
                    f"Could not enumerate serial ports: {self._port_error}"
                )
                return
            if not self._ports:
                self._port_status.set(
                    "No CH341 candidate detected. Put the tester in upgrade mode "
                    "and click Refresh."
                )
                return
            port = self._selected_port
            if port is None:
                self._port_status.set(
                    f"{len(self._ports)} CH341 candidate(s) detected; select one."
                )
                return
            error = port_validation_error(port)
            if error:
                self._port_status.set(f"Unsupported device: {error}")
            else:
                self._port_status.set(
                    f"Selected {port.path} ({port.vendor}:{port.product})."
                )

        def _update_controls(self) -> None:
            idle_state = "disabled" if self._busy else "normal"
            self.browse_btn.configure(state=idle_state)
            self.refresh_btn.configure(state=idle_state)
            self.port_combo.configure(state="disabled" if self._busy else "readonly")
            self.confirm_check.configure(state=idle_state)
            self.close_btn.configure(state="disabled" if self._busy else "normal")
            port_ok = (
                self._selected_port is not None
                and port_validation_error(self._selected_port) is None
            )
            ready = (
                not self._busy
                and self._image is not None
                and self._carrier is not None
                and port_ok
                and bool(self._confirm.get())
            )
            self.flash_btn.configure(state="normal" if ready else "disabled")

        # -------------------------------------------------------------- flashing
        def start_flash(self) -> None:
            if self._busy:
                return
            port = self._selected_port
            image = self._image
            carrier = self._carrier
            if port is None or image is None or carrier is None or not self._confirm.get():
                return
            try:
                flasher.validate_flash_port(port)
            except flasher.UpdaterError as exc:
                messagebox.showerror("Unsupported port", str(exc), parent=self)
                return
            kind = "stock recovery image" if image.kind == "stock" else "OpenLCR raw firmware"
            confirmation = (
                "Flash this image to the tester?\n\n"
                f"File: {image.name}\n"
                f"Type: {kind}\n"
                f"Size: {len(image.data):,} bytes\n"
                f"SHA-256: {image.sha256}\n\n"
                f"Port: {port.path} ({port.vendor}:{port.product})\n"
                f"Packets: {len(carrier.blocks)}\n\n"
                "Every flash erases calibration and settings. The CH341 bridge "
                "cannot identify the tester model. Do not disconnect USB or close "
                "this window during the transfer."
            )
            if not messagebox.askyesno(
                "Confirm firmware flash", confirmation, icon="warning", parent=self
            ):
                return

            self._busy = True
            self._confirm.set(False)
            self.progress.configure(maximum=max(1, len(carrier.blocks)), value=0)
            self._status.set("Opening serial port and sending start command...")
            self._update_controls()
            threading.Thread(
                target=self._flash_worker,
                args=(port.path, carrier.blocks),
                daemon=True,
            ).start()

        def _flash_worker(self, port_path: Path, blocks: tuple[bytes, ...]) -> None:
            def progress(index: int, total: int) -> None:
                self._queue.put(("progress", index, total))

            try:
                response = flasher.transfer(port_path, blocks, progress=progress)
            except BaseException as exc:  # keep the UI responsive on any failure
                self._queue.put(("error", exc))
            else:
                self._queue.put(("done", response))

        def _poll_queue(self) -> None:
            try:
                while True:
                    message = self._queue.get_nowait()
                    kind = message[0]
                    if kind == "progress":
                        self._on_progress(message[1], message[2])
                    elif kind == "done":
                        self._on_flash_done(message[1])
                    elif kind == "error":
                        self._on_flash_error(message[1])
            except queue.Empty:
                pass
            if self.winfo_exists():
                self._poll_job = self.after(POLL_MS, self._poll_queue)

        def _on_progress(self, index: int, total: int) -> None:
            self.progress.configure(maximum=max(1, total), value=index)
            self._status.set(
                f"Sending firmware: {index}/{total} blocks ({index * 100 / total:.1f}%)"
            )

        def _on_flash_done(self, response: bytes) -> None:
            self._busy = False
            self.progress.configure(value=int(float(self.progress.cget("maximum"))))
            self._status.set("Transfer complete - bootloader acknowledged.")
            self._update_controls()
            if self._carrier is not None and self._carrier.final_page_erased:
                tail = (
                    "Wait for the tester to restart. On first boot, keep all three "
                    "sockets empty to complete open-socket calibration, or "
                    "short-press ZENER/MODE to skip and save safe defaults."
                )
            else:
                tail = "Wait for the tester to restart and verify it boots normally."
            messagebox.showinfo(
                "Flash complete",
                "Bootloader acknowledgement received:\n"
                f"{response.hex(' ')}\n\n"
                "This confirms only the stock vendor ACK rule; there is no "
                "firmware read-back or independent verification.\n\n"
                f"{tail}",
                parent=self,
            )

        def _on_flash_error(self, exc: BaseException) -> None:
            self._busy = False
            self._status.set("Flashing failed - see error message.")
            self._update_controls()
            detail = str(exc)
            if isinstance(exc, PermissionError):
                detail += "\n" + flasher.permission_hint()
            messagebox.showerror(
                "Flash failed",
                "Transfer failed or was interrupted.\n\n"
                f"{detail}\n\n"
                "The tester may have been written or left partially flashed. Do "
                "not retry blindly; inspect the tester and follow "
                "docs/recovery.md.",
                parent=self,
            )

        def _on_close(self) -> None:
            if self._busy:
                messagebox.showwarning(
                    "Flash in progress",
                    "Do not close the window or disconnect USB while flashing is "
                    "in progress. Wait for the transfer to finish.",
                    parent=self,
                )
                return
            if self._poll_job is not None:
                try:
                    self.after_cancel(self._poll_job)
                except tk.TclError:
                    pass
                self._poll_job = None
            self.destroy()


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.version:
        _emit(f"{APP_TITLE} {__version__}")
        return 0
    if args.self_test:
        return self_test()
    if tk is None:
        _emit(
            "Tkinter is not available. Install the Python Tk package "
            "(for example python3-tk on Debian/Ubuntu) and retry.",
            error=True,
        )
        return 1
    try:
        app = FlasherApp(initial_image=args.image)
    except tk.TclError as exc:
        _emit(f"Could not open {APP_TITLE}: {exc}", error=True)
        return 1
    app.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

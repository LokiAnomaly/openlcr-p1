import io
import struct
import tempfile
import time
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

from tools import flasher
from tools import flasher_gui


def _valid_openlcr_bytes() -> bytes:
    vector = flasher.APP_BASE + 0xC1
    vectors = [flasher.MSP_TOP, vector] + [0] * 14 + [vector] * 32
    return struct.pack("<48I", *vectors) + b"\x00" * 64


def _tk_available() -> bool:
    if flasher_gui.tk is None:
        return False
    try:
        root = flasher_gui.tk.Tk()
        root.withdraw()
        root.destroy()
        return True
    except Exception:
        return False


class FlasherGuiHelperTests(unittest.TestCase):
    def test_load_plan_for_stock_image(self):
        image, carrier = flasher_gui.load_flash_plan(flasher.DEFAULT_STOCK)
        self.assertEqual(image.kind, "stock")
        self.assertFalse(carrier.final_page_erased)
        self.assertEqual(len(carrier.blocks), 116)
        text = flasher_gui.format_image_plan(image, carrier)
        self.assertIn("Stock FNIRSI LCR-P1 v1.2.0", text)
        self.assertIn("Final page: stock final page preserved", text)

    def test_load_plan_for_openlcr_image(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "openlcr.bin"
            path.write_bytes(_valid_openlcr_bytes())
            image, carrier = flasher_gui.load_flash_plan(path)
        self.assertEqual(image.kind, "openlcr")
        self.assertTrue(carrier.final_page_erased)
        self.assertEqual(len(carrier.blocks), 116)
        text = flasher_gui.format_image_plan(image, carrier)
        self.assertIn("OpenLCR-P1 raw firmware", text)
        self.assertIn("Final page: erased (0xFF)", text)

    def test_invalid_image_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.bin"
            path.write_bytes(b"not firmware")
            with self.assertRaises(flasher.UpdaterError):
                flasher_gui.load_flash_plan(path)

    def test_port_description_and_validation(self):
        good = flasher.Port(
            Path("ttyUSB0"), "1a86", "7523", "ch341-uart", "USB Serial"
        )
        bad = flasher.Port(
            Path("ttyUSB1"), "0403", "6001", "ftdi_sio", "Other serial"
        )
        self.assertIn("ttyUSB0", flasher_gui.describe_port(good))
        self.assertIn("1a86:7523", flasher_gui.describe_port(good))
        self.assertIsNone(flasher_gui.port_validation_error(good))
        error = flasher_gui.port_validation_error(bad)
        self.assertIsNotNone(error)
        self.assertIn("expected 1a86:7523", error)

    def test_version_and_self_test(self):
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertEqual(flasher_gui.main(["--version"]), 0)
        self.assertIn("OpenLCR Flasher", output.getvalue())
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertEqual(flasher_gui.main(["--self-test"]), 0)
        self.assertIn("self-test OK", output.getvalue())
        self.assertIn("Stock FNIRSI LCR-P1", output.getvalue())


@unittest.skipUnless(_tk_available(), "Tk display is not available")
class FlasherGuiTkTests(unittest.TestCase):
    def setUp(self):
        self.port = flasher.Port(
            Path("ttyUSB0"), "1a86", "7523", "ch341-uart", "USB Serial"
        )
        self.discover_patch = patch.object(
            flasher, "discover_ports", return_value=[self.port]
        )
        self.discover_patch.start()
        self.app = flasher_gui.FlasherApp()
        self.app.withdraw()

    def tearDown(self):
        try:
            if self.app.winfo_exists():
                self.app._busy = False
                self.app.update()
                self.app._on_close()
        except Exception:
            pass
        self.discover_patch.stop()

    def _wait_idle(self, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while self.app._busy and time.monotonic() < deadline:
            self.app.update()
            time.sleep(0.01)
        self.app.update()
        self.assertFalse(self.app._busy, "flash worker did not finish")

    def test_initial_state_and_port_selection(self):
        self.assertEqual(len(self.app.port_combo["values"]), 1)
        self.assertIsNotNone(self.app._selected_port)
        self.assertEqual(str(self.app._selected_port.path), "ttyUSB0")
        self.assertTrue(self.app.flash_btn.instate(["disabled"]))
        self.assertFalse(self.app._confirm.get())

    def test_port_enumeration_error_is_preserved(self):
        with patch.object(
            flasher, "discover_ports", side_effect=OSError("scan failed")
        ):
            self.app.refresh_ports()
        self.assertIn(
            "Could not enumerate serial ports: scan failed",
            self.app._port_status.get(),
        )
        self.assertIsNone(self.app._selected_port)
        self.assertTrue(self.app.flash_btn.instate(["disabled"]))

    def test_load_image_enables_flash_only_after_confirmation(self):
        self.assertTrue(self.app.load_image(flasher.DEFAULT_STOCK))
        info = self.app.info_text.get("1.0", "end")
        self.assertIn("Stock FNIRSI LCR-P1 v1.2.0", info)
        self.assertIn("no serial port was opened", info)
        self.assertTrue(self.app.flash_btn.instate(["disabled"]))
        self.app._confirm.set(True)
        self.app._update_controls()
        self.assertFalse(self.app.flash_btn.instate(["disabled"]))

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "openlcr.bin"
            path.write_bytes(_valid_openlcr_bytes())
            self.assertTrue(self.app.load_image(path))
        self.assertIn("OpenLCR-P1 raw firmware", self.app.info_text.get("1.0", "end"))

    def test_successful_flash_updates_progress_and_state(self):
        self.assertTrue(self.app.load_image(flasher.DEFAULT_STOCK))
        self.app._confirm.set(True)
        self.app._update_controls()
        calls = {}

        def fake_transfer(port_path, blocks, progress=None):
            calls["port"] = port_path
            calls["blocks"] = len(blocks)
            for index in range(1, len(blocks) + 1):
                progress(index, len(blocks))
            return bytes.fromhex("ac 55 03")

        with patch.object(flasher_gui.messagebox, "askyesno", return_value=True), \
                patch.object(flasher_gui.messagebox, "showinfo") as showinfo, \
                patch.object(flasher, "transfer", side_effect=fake_transfer):
            self.app.start_flash()
            self.assertTrue(self.app._busy)
            self._wait_idle()

        self.assertEqual(calls["port"], Path("ttyUSB0"))
        self.assertEqual(calls["blocks"], 116)
        self.assertEqual(float(self.app.progress.cget("value")), 116.0)
        self.assertIn("complete", self.app._status.get().lower())
        showinfo.assert_called_once()
        self.assertFalse(self.app._confirm.get())
        self.assertTrue(self.app.flash_btn.instate(["disabled"]))

    def test_failed_flash_reports_error_and_unlocks_ui(self):
        self.assertTrue(self.app.load_image(flasher.DEFAULT_STOCK))
        self.app._confirm.set(True)
        self.app._update_controls()
        with patch.object(flasher_gui.messagebox, "askyesno", return_value=True), \
                patch.object(flasher_gui.messagebox, "showerror") as showerror, \
                patch.object(flasher, "transfer", side_effect=PermissionError("denied")):
            self.app.start_flash()
            self._wait_idle()

        showerror.assert_called_once()
        message = str(showerror.call_args.args[1])
        self.assertIn("denied", message)
        self.assertIn(flasher.permission_hint(), message)
        self.assertIn("Flashing failed", self.app._status.get())
        self.assertTrue(self.app.flash_btn.instate(["disabled"]))

    def test_close_is_blocked_while_busy(self):
        self.app._busy = True
        with patch.object(flasher_gui.messagebox, "showwarning") as warning:
            self.app._on_close()
        warning.assert_called_once()
        self.assertTrue(self.app.winfo_exists())

    def test_confirm_checkbox_toggles_and_honours_disabled_state(self):
        self.assertFalse(self.app._confirm.get())
        self.app.confirm_check.toggle()
        self.assertTrue(self.app._confirm.get())
        self.app.confirm_check.set_enabled(False)
        self.app.confirm_check.toggle()
        self.assertTrue(self.app._confirm.get())
        self.app.confirm_check.set_enabled(True)
        self.app.confirm_check.toggle()
        self.assertFalse(self.app._confirm.get())


if __name__ == "__main__":
    unittest.main()

import csv
import io
import json
import unittest

from companion import measurements


class CompanionTests(unittest.TestCase):
    def setUp(self):
        self.sample = {
            "seq": 7, "kind": "resistor", "pins": {"1": "terminal", "3": "terminal"},
            "readings": {"resistance": {"value": 4702, "exp": -1, "unit": "ohm"}},
        }

    def encode(self):
        return measurements.PREFIX + json.dumps(self.sample).encode() + b"\n"

    def test_decodes_sample_ignoring_stock_diagnostics(self):
        capture = io.BytesIO(b"Check Pin\r\n" + self.encode() + b"3, 1, 2\n")
        self.assertEqual(list(measurements.records(capture)), [self.sample])

    def test_csv_preserves_fixed_point_and_pins(self):
        output = io.StringIO()
        measurements.export_csv([self.sample], output)
        row, = csv.DictReader(io.StringIO(output.getvalue()))
        self.assertEqual((row["value"], row["exp"], row["unit"]), ("4702", "-1", "ohm"))
        self.assertEqual((row["pin1"], row["pin2"], row["pin3"]), ("terminal", "", "terminal"))

    def test_bad_line_size_incomplete_and_duplicate_key(self):
        for line in (self.encode()[:-1], measurements.PREFIX + b" " * 1024 + b"\n",
                     self.encode().replace(b'"seq": 7', b'"seq": 7, "seq": 8')):
            with self.subTest(line=line[:40]), self.assertRaisesRegex(ValueError, "line 2"):
                list(measurements.records(io.BytesIO(b"header\n" + line)))

    def test_invalid_decimal_and_units(self):
        reading = self.sample["readings"]["resistance"]
        for key, bad in (("unit", "spam"), ("exp", True), ("exp", 19), ("value", 1.1)):
            with self.subTest(key=key, bad=bad):
                original = reading[key]
                reading[key] = bad
                with self.assertRaises(ValueError):
                    list(measurements.records(io.BytesIO(self.encode())))
                reading[key] = original

    def test_oversize_diagnostic_tail_cannot_start_a_record(self):
        noise = b"x" * (measurements.MAX_LINE + 1) + self.encode()
        capture = io.BytesIO(noise + self.encode())
        self.assertEqual(list(measurements.records(capture)), [self.sample])

    def test_summarize_tracks_exact_stats_gaps_and_resets(self):
        samples = [
            {
                "seq": 1, "kind": "resistor", "pins": {"1": "terminal", "3": "terminal"},
                "readings": {"resistance": {"value": 4700, "exp": -1, "unit": "ohm"}},
            },
            {
                "seq": 4, "kind": "resistor", "pins": {"1": "terminal", "3": "terminal"},
                "readings": {"resistance": {"value": 472, "exp": 0, "unit": "ohm"}},
            },
            {
                "seq": 2, "kind": "resistor", "pins": {"1": "terminal", "3": "terminal"},
                "readings": {"resistance": {"value": 4706, "exp": -1, "unit": "ohm"}},
            },
        ]
        summary = measurements.summarize(samples)
        self.assertEqual(summary["record_count"], 3)
        self.assertEqual(summary["seq_gaps"], [{"from": 2, "to": 3, "missing": 2}])
        self.assertEqual(summary["seq_resets"], [{"from": 4, "to": 2}])
        self.assertEqual(summary["series"], [{
            "kind": "resistor",
            "reading": "resistance",
            "unit": "ohm",
            "count": 3,
            "min": "470",
            "max": "472",
            "mean": "470.8666666666666666666666667",
        }])

    def test_summarize_empty(self):
        self.assertEqual(measurements.summarize([]), {
            "record_count": 0, "seq_gaps": [], "seq_resets": [], "series": [],
        })

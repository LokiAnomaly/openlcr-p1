"""Read proposed OpenLCR/1 measurement records from a saved serial capture."""

import argparse
import csv
from decimal import Decimal
import json
from pathlib import Path
import re
import sys
from contextlib import nullcontext

PREFIX = b"OpenLCR/1 "
MAX_LINE = 1024
UNITS = ("ohm", "F", "H", "V", "A", "ratio", "percent")
IDENTIFIER = re.compile(r"[a-z][a-z0-9_]{0,31}")


def identifier(value):
    return isinstance(value, str) and IDENTIFIER.fullmatch(value) is not None


def strict_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key!r}")
        result[key] = value
    return result


def decode_record(line):
    if not line.endswith(b"\n"):
        raise ValueError("incomplete record")
    record = json.loads(line[len(PREFIX):].decode("utf-8"), object_pairs_hook=strict_object)
    if not isinstance(record, dict) or set(record) != {"seq", "kind", "pins", "readings"}:
        raise ValueError("invalid record fields")
    if type(record["seq"]) is not int or not 0 <= record["seq"] < 2**32:
        raise ValueError("invalid sequence number")
    if not identifier(record["kind"]):
        raise ValueError("invalid component kind")
    pins = record["pins"]
    if (not isinstance(pins, dict) or not set(pins).issubset({"1", "2", "3"})
            or any(not identifier(role) for role in pins.values())):
        raise ValueError("invalid socket pins")
    values = record["readings"]
    if not isinstance(values, dict) or not values:
        raise ValueError("record requires readings")
    for name, value in values.items():
        if not identifier(name) or not isinstance(value, dict) or set(value) != {"value", "exp", "unit"}:
            raise ValueError("invalid reading fields")
        if type(value["value"]) is not int or not -(2**31) <= value["value"] < 2**31:
            raise ValueError("invalid measurement mantissa")
        if type(value["exp"]) is not int or not -18 <= value["exp"] <= 18:
            raise ValueError("invalid decimal exponent")
        if value["unit"] not in UNITS:
            raise ValueError("invalid measurement unit")
    return record


def records(stream):
    line_number = 0
    while line := stream.readline(MAX_LINE + 1):
        line_number += 1
        if not line.startswith(PREFIX):
            # Skip diagnostics a chunk at a time without treating their tails
            # as the start of a new line.
            while not line.endswith(b"\n") and len(line) > MAX_LINE:
                line = stream.readline(MAX_LINE + 1)
            continue
        if len(line) > MAX_LINE:
            raise ValueError(f"line {line_number}: record exceeds {MAX_LINE} bytes")
        try:
            yield decode_record(line)
        except (ValueError, RecursionError) as exc:
            raise ValueError(f"line {line_number}: {exc}") from exc


def export_csv(results, stream):
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(("seq", "kind", "pin1", "pin2", "pin3", "reading", "value", "exp", "unit"))
    for entry in results:
        pins = entry["pins"]
        for name, reading in entry["readings"].items():
            writer.writerow((entry["seq"], entry["kind"], pins.get("1", ""), pins.get("2", ""),
                             pins.get("3", ""), name, reading["value"], reading["exp"], reading["unit"]))


def summarize(results):
    """Aggregate exact Decimal min/max/mean statistics and sequence discontinuities."""
    count = 0
    previous_seq = None
    seq_gaps = []
    seq_resets = []
    groups = {}

    for entry in results:
        count += 1
        seq = entry["seq"]
        if previous_seq is not None:
            if seq == previous_seq + 1:
                pass
            elif seq > previous_seq + 1:
                seq_gaps.append({"from": previous_seq + 1, "to": seq - 1, "missing": seq - previous_seq - 1})
            else:
                seq_resets.append({"from": previous_seq, "to": seq})
        previous_seq = seq

        for name, reading in entry["readings"].items():
            amount = Decimal(reading["value"]).scaleb(reading["exp"])
            key = (entry["kind"], name, reading["unit"])
            bucket = groups.get(key)
            if bucket is None:
                groups[key] = {"count": 1, "min": amount, "max": amount, "sum": amount}
            else:
                bucket["count"] += 1
                if amount < bucket["min"]:
                    bucket["min"] = amount
                if amount > bucket["max"]:
                    bucket["max"] = amount
                bucket["sum"] += amount

    series = [
        {
            "kind": kind,
            "reading": name,
            "unit": unit,
            "count": stats["count"],
            "min": format(stats["min"].normalize(), "f"),
            "max": format(stats["max"].normalize(), "f"),
            "mean": format((stats["sum"] / stats["count"]).normalize(), "f"),
        }
        for (kind, name, unit), stats in sorted(groups.items())
    ]
    return {
        "record_count": count,
        "seq_gaps": seq_gaps,
        "seq_resets": seq_resets,
        "series": series,
    }


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("capture", nargs="?", default="-", help="capture path or - for stdin")
    cli.add_argument("--format", choices=("json", "csv", "summary"), default="json")
    args = cli.parse_args(argv)
    try:
        path = Path(args.capture)
        if args.capture != "-" and not path.is_file():
            raise ValueError("use a regular capture file or stdin")
        input_file = nullcontext(sys.stdin.buffer) if args.capture == "-" else path.open("rb")
        with input_file as stream:
            results = records(stream)
            if args.format == "csv":
                export_csv(results, sys.stdout)
            elif args.format == "summary":
                print(json.dumps(summarize(results), indent=2, sort_keys=True))
            else:
                for record in results:
                    print(json.dumps(record, separators=(",", ":"), sort_keys=True))
    except (OSError, ValueError) as exc:
        print(f"openlcr-measurements: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

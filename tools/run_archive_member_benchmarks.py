#!/usr/bin/env python3
"""Run generated ZIP/CBZ member-read benchmarks and summarize percentiles."""

from __future__ import annotations

import argparse
import csv
import json
import random
import statistics
import subprocess
from pathlib import Path


METRICS = ("listing_ms", "read_open_ms", "member_lookup_ms", "header_scan_ms",
           "member_read_ms", "member_extract_ms", "decode_ms", "first_qt_paint_ms",
           "total_ms")


def percentile(values: list[float], pct: float) -> float:
    ordered = sorted(values)
    position = (len(ordered) - 1) * pct / 100.0
    lower = int(position)
    upper = min(lower + 1, len(ordered) - 1)
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (position - lower)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("fixtures", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--modes", nargs="+", choices=("libarchive", "indexed"),
                        default=["libarchive"])
    parser.add_argument("--positions", nargs="+",
                        choices=("early", "middle", "trace_315", "late"))
    parser.add_argument("--archive-contains", action="append", default=[])
    parser.add_argument("--no-trace", action="store_true",
                        help="disable NavigationPerformance observer instrumentation")
    parser.add_argument("--runs", type=int, default=21)
    parser.add_argument("--warmups", type=int, default=1)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(f"refusing to overwrite benchmark output: {args.output}")
    manifest = args.fixtures / "fixture_manifest.csv"
    if not manifest.is_file():
        raise FileNotFoundError(f"generated fixture manifest missing: {manifest}")
    with manifest.open(newline="", encoding="utf-8") as stream:
        records = list(csv.DictReader(stream))
    if args.positions:
        records = [record for record in records if record["position"] in args.positions]
    if args.archive_contains:
        records = [record for record in records if any(
            token in record["archive"] for token in args.archive_contains)]
    if not records:
        raise RuntimeError("generated fixture manifest is empty")
    for record in records:
        archive = args.fixtures / record["archive"]
        if archive.parent.resolve() != args.fixtures.resolve() or not archive.is_file():
            raise RuntimeError("manifest archive is missing or escapes generated fixture root")

    raw: list[dict[str, object]] = []
    rng = random.Random(0xD4EA)
    shuffled = list(records)
    for record in shuffled:
        for mode in args.modes:
            command = [str(args.executable), mode, str(args.fixtures / record["archive"]),
                       record["member"], record["member_index"], record["member_sha256"]]
            if args.no_trace:
                command.append("--no-trace")
            for _ in range(args.warmups):
                result = subprocess.run(command, capture_output=True, text=True, check=False)
                if result.returncode != 0:
                    raise RuntimeError(f"warm-up failed for {mode} {record['position']} member: "
                                       f"{result.stderr} {result.stdout}")
    for iteration in range(1, args.runs + 1):
        run_order = [(record, mode) for record in records for mode in args.modes]
        rng.shuffle(run_order)
        for record, mode in run_order:
            command = [str(args.executable), mode, str(args.fixtures / record["archive"]),
                       record["member"], record["member_index"], record["member_sha256"]]
            if args.no_trace:
                command.append("--no-trace")
            result = subprocess.run(command, capture_output=True, text=True, check=False)
            if result.returncode != 0:
                raise RuntimeError(f"benchmark failed for generated {record['position']} member: "
                                   f"{result.stderr} {result.stdout}")
            sample = json.loads(result.stdout)
            if not sample.get("ok") or sample["member_sha256"] != record["member_sha256"]:
                raise RuntimeError("member content parity validation failed")
            sample.update({"archive": record["archive"], "mode": mode,
                           "compression": record["compression"],
                           "position": record["position"], "iteration": iteration})
            raw.append(sample)
    args.output.mkdir(parents=True, exist_ok=False)
    with (args.output / "raw_samples.csv").open("x", newline="", encoding="utf-8") as stream:
        fields = ["archive", "mode", "compression", "position", "iteration", "ok", "target_index",
                  "member_bytes", "member_sha256", "headers_scanned", "data_skips",
                  *METRICS, "image_width", "image_height", "peak_working_set_bytes"]
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(raw)

    summary: list[dict[str, object]] = []
    for archive in sorted({str(row["archive"]) for row in raw}):
        for mode in args.modes:
            for position in ("early", "middle", "trace_315", "late"):
                samples = [row for row in raw if row["archive"] == archive and
                           row["mode"] == mode and row["position"] == position]
                if not samples:
                    continue
                row: dict[str, object] = {"archive": archive, "mode": mode,
                                          "compression": samples[0]["compression"],
                                          "position": position, "runs": len(samples),
                                          "target_index": samples[0]["target_index"],
                                          "member_bytes": samples[0]["member_bytes"],
                                          "member_sha256": samples[0]["member_sha256"],
                                          "headers_scanned": samples[0]["headers_scanned"],
                                          "data_skips": samples[0]["data_skips"],
                                          "peak_working_set_bytes_p50": int(statistics.median(
                                              int(sample["peak_working_set_bytes"])
                                              for sample in samples)),
                                          "peak_working_set_bytes_max": max(
                                              int(sample["peak_working_set_bytes"])
                                              for sample in samples)}
                for metric in METRICS:
                    values = [float(sample[metric]) for sample in samples]
                    row[f"{metric}_p50"] = statistics.median(values)
                    row[f"{metric}_p95"] = percentile(values, 95)
                    row[f"{metric}_p99"] = percentile(values, 99)
                    row[f"{metric}_max"] = max(values)
                summary.append(row)
    with (args.output / "summary.csv").open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=summary[0].keys())
        writer.writeheader()
        writer.writerows(summary)
    print(f"raw={args.output / 'raw_samples.csv'}")
    print(f"summary={args.output / 'summary.csv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

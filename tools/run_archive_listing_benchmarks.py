#!/usr/bin/env python3
"""Run paired ZIP/CBZ listing benchmarks in fresh processes."""

from __future__ import annotations

import argparse
import csv
import json
import random
import statistics
import subprocess
from pathlib import Path


MODES = ("production", "all", "zip_seekable")


def percentile(values: list[float], percentage: float) -> float:
    ordered = sorted(values)
    if len(ordered) == 1:
        return ordered[0]
    position = (len(ordered) - 1) * percentage / 100.0
    lower = int(position)
    upper = min(lower + 1, len(ordered) - 1)
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (position - lower)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("fixtures", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--libzip-executable", type=Path)
    parser.add_argument("--baseline-executable", type=Path,
                        help="pre-optimization benchmark executable for paired before/after runs")
    parser.add_argument("--block-sweep", action="store_true",
                        help="also test libarchive's smaller read blocks")
    parser.add_argument("--fixture-contains", action="append", default=[],
                        help="benchmark only fixtures whose names contain this text")
    parser.add_argument("--runs", type=int, default=21)
    parser.add_argument("--warmups", type=int, default=1)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(f"refusing to overwrite benchmark output: {args.output}")
    fixtures = sorted(path for path in args.fixtures.iterdir()
                      if path.suffix.lower() in (".zip", ".cbz") and
                      (not args.fixture_contains or
                       any(token in path.name for token in args.fixture_contains)))
    if not fixtures:
        raise RuntimeError("no generated ZIP/CBZ fixtures found")

    raw: list[dict[str, object]] = []
    modes = list(MODES)
    if args.baseline_executable is not None:
        modes.append("baseline")
    if args.block_sweep:
        modes.extend(("all_16k", "all_4k", "all_1k",
                      "zip_seekable_16k", "zip_seekable_4k"))
    if args.libzip_executable is not None:
        modes.append("libzip")

    def executable_for(mode: str) -> Path:
        if mode == "libzip":
            return args.libzip_executable
        if mode == "baseline":
            return args.baseline_executable
        return args.executable

    def executable_mode(mode: str) -> str:
        return "production" if mode == "baseline" else mode

    rng = random.Random(0xD4EA)
    for fixture in fixtures:
        for mode in modes:
            for _ in range(args.warmups):
                completed = subprocess.run([str(executable_for(mode)), executable_mode(mode),
                                            str(fixture)],
                                           capture_output=True, text=True, check=False)
                if completed.returncode != 0:
                    raise RuntimeError(f"warmup failed: {fixture.name} {mode}: "
                                       f"{completed.stderr} {completed.stdout}")
        for run in range(args.runs):
            run_modes = list(modes)
            rng.shuffle(run_modes)
            for mode in run_modes:
                completed = subprocess.run([str(executable_for(mode)), executable_mode(mode),
                                            str(fixture)],
                                           capture_output=True, text=True, check=False)
                if completed.returncode != 0:
                    raise RuntimeError(f"benchmark failed: {fixture.name} {mode}: "
                                       f"{completed.stderr} {completed.stdout}")
                row = json.loads(completed.stdout)
                row["fixture"] = fixture.name
                row["run"] = run + 1
                row["mode"] = mode
                if row["entries"] == 0:
                    raise RuntimeError(f"empty archive result: {fixture.name} {mode}")
                raw.append(row)
        print(f"completed {fixture.name}")

    args.output.mkdir(parents=True, exist_ok=False)
    raw_path = args.output / "raw_samples.csv"
    with raw_path.open("x", newline="", encoding="utf-8") as stream:
        fields = ["fixture", "run", "mode", "ok", "entries", "images", "format",
                  "listing_ms", "reader_opens", "reader_open_ms", "header_scan_ms",
                  "metadata_queries", "attribute_queries", "read_calls",
                  "bytes_read", "seek_calls",
                  "skip_calls", "bytes_skipped", "image_paths_hash",
                  "peak_working_set_bytes", "error"]
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(raw)

    aggregate: list[dict[str, object]] = []
    for fixture in fixtures:
        for mode in modes:
            samples = [row for row in raw
                       if row["fixture"] == fixture.name and row["mode"] == mode]
            times = [float(row["listing_ms"]) for row in samples]
            memories = [int(row["peak_working_set_bytes"]) for row in samples]
            first = samples[0]
            aggregate.append({
                "fixture": fixture.name,
                "mode": mode,
                "runs": len(samples),
                "entries": first["entries"],
                "images": first["images"],
                "format": first["format"],
                "image_paths_hash": first["image_paths_hash"],
                "listing_p50_ms": statistics.median(times),
                "listing_p95_ms": percentile(times, 95),
                "listing_worst_ms": max(times),
                "peak_working_set_median_bytes": int(statistics.median(memories)),
                "peak_working_set_worst_bytes": max(memories),
                "reader_opens": first["reader_opens"],
                "reader_open_ms": first["reader_open_ms"],
                "header_scan_ms": first["header_scan_ms"],
                "metadata_queries": first["metadata_queries"],
                "attribute_queries": first["attribute_queries"],
                "read_calls": first["read_calls"],
                "bytes_read": first["bytes_read"],
                "seek_calls": first["seek_calls"],
                "skip_calls": first["skip_calls"],
                "bytes_skipped": first["bytes_skipped"],
            })
    summary_path = args.output / "summary.csv"
    with summary_path.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=aggregate[0].keys())
        writer.writeheader()
        writer.writerows(aggregate)
    print(f"raw={raw_path}")
    print(f"summary={summary_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Compare generated-fixture sequential reads with and without a reused ZIP index."""

from __future__ import annotations

import argparse
import csv
import json
import random
import statistics
import subprocess
from pathlib import Path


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
    parser.add_argument("--archive-contains", action="append", default=[])
    parser.add_argument("--runs", type=int, default=21)
    parser.add_argument("--warmups", type=int, default=1)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(f"refusing to overwrite benchmark output: {args.output}")
    manifest_path = args.fixtures / "fixture_manifest.csv"
    if not manifest_path.is_file():
        raise FileNotFoundError("generated-fixture manifest is missing")
    with manifest_path.open(newline="", encoding="utf-8") as stream:
        manifest = list(csv.DictReader(stream))
    archives = sorted({record["archive"] for record in manifest
                       if not args.archive_contains or any(
                           marker in record["archive"] for marker in args.archive_contains)})
    if not archives:
        raise RuntimeError("no generated archives matched the requested fixture filter")

    targets_by_archive: dict[str, list[dict[str, str]]] = {}
    for archive_name in archives:
        archive_path = args.fixtures / archive_name
        if archive_path.parent.resolve() != args.fixtures.resolve() or not archive_path.is_file():
            raise RuntimeError("generated manifest path escapes the fixture root")
        targets_by_archive[archive_name] = sorted(
            (record for record in manifest if record["archive"] == archive_name),
            key=lambda record: int(record["member_index"]))
        if not targets_by_archive[archive_name]:
            raise RuntimeError("generated archive has no target members in its manifest")

    modes = ("libarchive", "libzip-fresh", "libzip-reuse")
    rng = random.Random(0xA11CE)
    raw: list[dict[str, object]] = []
    for archive_name in archives:
        targets = targets_by_archive[archive_name]
        command_tail = [item for target in targets
                        for item in (target["member"], target["member_index"],
                                     target["member_sha256"])]
        fixture = args.fixtures / archive_name
        for mode in modes:
            command = [str(args.executable), mode, str(fixture), *command_tail]
            for _ in range(args.warmups):
                warmup = subprocess.run(command, capture_output=True, text=True, check=False)
                if warmup.returncode != 0:
                    raise RuntimeError(f"warm-up failed for {mode} generated fixture: "
                                       f"{warmup.stderr} {warmup.stdout}")
        for iteration in range(1, args.runs + 1):
            run_modes = list(modes)
            rng.shuffle(run_modes)
            for mode in run_modes:
                command = [str(args.executable), mode, str(fixture), *command_tail]
                completed = subprocess.run(command, capture_output=True, text=True, check=False)
                if completed.returncode != 0:
                    raise RuntimeError(f"sequence benchmark failed for {mode}: "
                                       f"{completed.stderr} {completed.stdout}")
                result = json.loads(completed.stdout)
                if not result.get("ok") or len(result["members"]) != len(targets):
                    raise RuntimeError("sequence benchmark returned incomplete output")
                for target, sample in zip(targets, result["members"], strict=True):
                    if (sample["index"] != int(target["member_index"]) or
                            sample["sha256"] != target["member_sha256"] or
                            sample["bytes"] != int(target["member_bytes"])):
                        raise RuntimeError("sequence benchmark content parity failed")
                    raw.append({
                        "archive": archive_name,
                        "mode": mode,
                        "compression": target["compression"],
                        "position": target["position"],
                        "run": iteration,
                        "target_index": sample["index"],
                        "member_bytes": sample["bytes"],
                        "member_sha256": sample["sha256"],
                        "shared_index_open_ms": result["shared_index_open_ms"],
                        "member_read_ms": sample["read_ms"],
                        "member_lookup_ms": sample["lookup_ms"],
                        "member_data_read_ms": sample["data_read_ms"],
                        "sequence_ms": result["sequence_ms"],
                    })
        print(f"completed {archive_name}")

    args.output.mkdir(parents=True, exist_ok=False)
    with (args.output / "raw_samples.csv").open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=raw[0].keys())
        writer.writeheader()
        writer.writerows(raw)

    summary: list[dict[str, object]] = []
    for archive_name in archives:
        for mode in modes:
            for position in ("early", "middle", "trace_315", "late"):
                samples = [row for row in raw if row["archive"] == archive_name and
                           row["mode"] == mode and row["position"] == position]
                if not samples:
                    continue
                sequence_times = [float(row["sequence_ms"]) for row in samples]
                read_times = [float(row["member_read_ms"]) for row in samples]
                open_times = [float(row["shared_index_open_ms"]) for row in samples]
                row: dict[str, object] = {
                    "archive": archive_name, "mode": mode,
                    "compression": samples[0]["compression"], "position": position,
                    "runs": len(samples), "target_index": samples[0]["target_index"],
                    "member_bytes": samples[0]["member_bytes"],
                    "member_sha256": samples[0]["member_sha256"],
                    "shared_index_open_ms_p50": statistics.median(open_times),
                    "sequence_ms_p50": statistics.median(sequence_times),
                    "sequence_ms_p95": percentile(sequence_times, 95),
                    "sequence_ms_p99": percentile(sequence_times, 99),
                    "sequence_amortized_per_member_ms_p50":
                        statistics.median(sequence_times) / len(targets_by_archive[archive_name]),
                    "member_read_ms_p50": statistics.median(read_times),
                    "member_read_ms_p95": percentile(read_times, 95),
                    "member_read_ms_p99": percentile(read_times, 99),
                }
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

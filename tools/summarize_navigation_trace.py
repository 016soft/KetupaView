#!/usr/bin/env python3
"""Offline standard-library summarizer for KetupaView schema-v1 navigation JSONL."""

from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any


def percentile(values: list[float], percent: float) -> float | None:
    if not values:
        return None
    ordered = sorted(values)
    position = (len(ordered) - 1) * percent / 100.0
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    fraction = position - lower
    return ordered[lower] * (1.0 - fraction) + ordered[upper] * fraction


def read_jsonl(path: Path) -> tuple[list[dict[str, Any]], dict[str, int]]:
    records: list[dict[str, Any]] = []
    diagnostics = Counter()
    with path.open("rb") as source:
        lines = source.read().splitlines(keepends=True)
    for index, raw in enumerate(lines):
        if not raw.strip():
            continue
        try:
            record = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            if index == len(lines) - 1 and not raw.endswith((b"\n", b"\r")):
                diagnostics["truncated_final_line_ignored"] += 1
            else:
                diagnostics["invalid_lines"] += 1
            continue
        if not isinstance(record, dict) or record.get("schema") != 1:
            diagnostics["unsupported_or_invalid_records"] += 1
            continue
        records.append(record)
    return records, dict(diagnostics)


def metric_summary(values: list[float]) -> dict[str, float | int | None]:
    return {
        "n": len(values),
        "p50_ms": percentile(values, 50),
        "p90_ms": percentile(values, 90),
        "p95_ms": percentile(values, 95),
        "min_ms": min(values) if values else None,
        "max_ms": max(values) if values else None,
        "mean_ms": statistics.fmean(values) if values else None,
    }


def summarize(records: list[dict[str, Any]], read_diagnostics: dict[str, int]) -> dict[str, Any]:
    sessions: dict[str, dict[str, Any]] = {}
    operations: dict[tuple[str, int], dict[str, Any]] = {}
    events_by_operation: dict[tuple[str, int], list[dict[str, Any]]] = defaultdict(list)
    outcomes: Counter[tuple[str, str, str]] = Counter()
    stage_counts: Counter[tuple[str, str, str]] = Counter()
    stage_durations: dict[tuple[str, str, str], list[float]] = defaultdict(list)
    diagnostics = Counter(read_diagnostics)
    seen_ends: Counter[tuple[str, int]] = Counter()
    seen_starts: Counter[tuple[str, int]] = Counter()

    for record in records:
        session = str(record.get("session", "unknown"))
        record_type = record.get("record")
        if record_type == "session_start":
            sessions[session] = {
                "scenario": record.get("scenario", "unspecified"),
                "os": record.get("os", "unknown"),
                "qt": record.get("qt", "unknown"),
                "storage_cache_state": record.get("storage_cache_state", "unknown"),
            }
        elif record_type == "session_end":
            current = sessions.setdefault(session, {"scenario": "unspecified"})
            current["session_end"] = {
                key: record.get(key, 0)
                for key in ("dropped_events", "incomplete_operations",
                            "duplicate_completions", "queue_watermark", "writer_errors")
            }
            diagnostics["dropped_events"] += int(record.get("dropped_events", 0) or 0)
        elif record_type == "event":
            op_value = record.get("op", 0)
            stage = str(record.get("stage", "unknown"))
            thread = str(record.get("thread", "unknown"))
            stage_counts[(session, stage, thread)] += 1
            duration = record.get("duration_ns")
            if isinstance(duration, (int, float)) and duration > 0:
                stage_durations[(session, stage, thread)].append(duration / 1_000_000.0)
            if not isinstance(op_value, int) or op_value <= 0:
                if stage in {"gui_event_loop_gap"}:
                    diagnostics["global_events_without_operation_id"] += 1
                else:
                    diagnostics["events_without_operation_id"] += 1
                continue
            key = (session, op_value)
            event_list = events_by_operation[key]
            event_list.append(record)
            operation = operations.setdefault(key, {"events": event_list})
            if stage == "command_received":
                seen_starts[key] += 1
                if seen_starts[key] > 1:
                    diagnostics["duplicate_command_starts"] += 1
                operation["kind"] = record.get("kind", "unknown")
                operation["input"] = record.get("input", "unknown")
                operation["received_ns"] = record.get("t_ns")
            elif stage == "canvas_image_set":
                operation.setdefault("image_set_ns", record.get("t_ns"))
            elif stage == "first_paint":
                operation.setdefault("first_paint_ns", record.get("t_ns"))
            elif stage == "operation_completed":
                operation["completed_marker"] = record.get("outcome")
            timestamp = record.get("t_ns")
            if isinstance(duration, (int, float)) and duration < 0:
                diagnostics["negative_durations"] += 1
            if isinstance(duration, (int, float)) and duration > 0 and isinstance(timestamp, (int, float)):
                operation.setdefault("timeline", []).append({
                    "stage": stage,
                    "thread": thread,
                    "start_ns": max(0, int(timestamp - duration)),
                    "end_ns": int(timestamp),
                    "duration_ns": int(duration),
                })
        elif record_type == "operation_end":
            op_value = record.get("op", 0)
            if not isinstance(op_value, int) or op_value <= 0:
                diagnostics["operation_ends_without_id"] += 1
                continue
            key = (session, op_value)
            seen_ends[key] += 1
            if seen_ends[key] > 1:
                diagnostics["duplicate_operation_ends"] += 1
            operation = operations.setdefault(key, {"events": events_by_operation[key]})
            operation["end"] = record
            operation["kind"] = record.get("kind", operation.get("kind", "unknown"))
            operation["input"] = record.get("input", operation.get("input", "unknown"))
            operation["direction"] = record.get("direction", "unknown")
            operation["collection_format"] = record.get("collection_format", "unknown")
            operation["outcome"] = record.get("outcome", "unknown")
            for metric_name in ("command_to_image_set_ns", "command_to_first_qt_paint_ns",
                                "image_set_to_first_qt_paint_ns"):
                metric_value = record.get(metric_name)
                if isinstance(metric_value, (int, float)) and metric_value < 0:
                    diagnostics["negative_operation_latencies"] += 1
            scenario = sessions.get(session, {}).get("scenario", "unspecified")
            outcomes[(str(scenario), str(operation["kind"]), str(operation["outcome"]))] += 1
        elif record_type == "run_context":
            sessions.setdefault(session, {"scenario": "unspecified"})["run_context"] = {
                key: record.get(key)
                for key in ("auto_orientation", "scaling_mode", "decoded_image_cache_enabled",
                            "scaled_image_cache_enabled",
                            "archive_entry_limit_bytes", "decoded_cache_cost_kib",
                            "scaled_cache_cost_kib", "storage_cache_state")
            }

    completed_keys = {key for key, operation in operations.items() if "end" in operation}
    command_keys = {
        key for key, operation in operations.items() if operation.get("received_ns") is not None
    }
    diagnostics["incomplete_command_operations"] += len(command_keys - completed_keys)

    grouped: dict[tuple[str, str], dict[str, Any]] = {}
    for key, operation in operations.items():
        end = operation.get("end")
        if end is None:
            continue
        session = key[0]
        scenario = str(sessions.get(session, {}).get("scenario", "unspecified"))
        kind = str(operation.get("kind", end.get("kind", "unknown")))
        direction = str(end.get("direction", "unknown"))
        collection_format = str(end.get("collection_format", "unknown"))
        group = grouped.setdefault((scenario, kind, direction, collection_format), {
            "scenario": scenario,
            "kind": kind,
            "direction": direction,
            "collection_format": collection_format,
            "operations": 0,
            "outcomes": Counter(),
            "cache_states": Counter(),
            "success_command_to_image_set_ms": [],
            "success_command_to_first_qt_paint_ms": [],
            "success_image_set_to_first_qt_paint_ms": [],
        })
        group["operations"] += 1
        outcome = str(end.get("outcome", "unknown"))
        group["outcomes"][outcome] += 1
        group["cache_states"][str(end.get("in_process_cache_state", "unknown"))] += 1
        if outcome == "success":
            for source_key, destination in (
                ("command_to_image_set_ns", "success_command_to_image_set_ms"),
                ("command_to_first_qt_paint_ns", "success_command_to_first_qt_paint_ms"),
                ("image_set_to_first_qt_paint_ns", "success_image_set_to_first_qt_paint_ms"),
            ):
                value = end.get(source_key)
                if isinstance(value, (int, float)) and value >= 0:
                    group[destination].append(value / 1_000_000.0)
        event_stages = {event.get("stage") for event in operation.get("events", [])}
        if "first_paint" in event_stages and "canvas_image_set" not in event_stages:
            diagnostics["paint_without_image_set"] += 1
        event_times = {
            event.get("stage"): event.get("t_ns")
            for event in operation.get("events", [])
            if event.get("stage") in {"first_paint", "canvas_image_set"}
        }
        paint_time = event_times.get("first_paint")
        set_time = event_times.get("canvas_image_set")
        if isinstance(paint_time, (int, float)) and isinstance(set_time, (int, float)) and paint_time < set_time:
            diagnostics["paint_before_image_set"] += 1

    summaries = []
    for group in sorted(grouped.values(), key=lambda item: (
            item["scenario"], item["kind"], item["direction"], item["collection_format"])):
        summaries.append({
            "scenario": group["scenario"],
            "kind": group["kind"],
            "direction": group["direction"],
            "collection_format": group["collection_format"],
            "operations": group["operations"],
            "outcomes": dict(sorted(group["outcomes"].items())),
            "cache_states": dict(sorted(group["cache_states"].items())),
            "command_to_image_set": metric_summary(group["success_command_to_image_set_ms"]),
            "command_to_first_qt_paint": metric_summary(
                group["success_command_to_first_qt_paint_ms"]),
            "image_set_to_first_qt_paint": metric_summary(
                group["success_image_set_to_first_qt_paint_ms"]),
        })

    stage_result: dict[str, dict[str, int]] = defaultdict(dict)
    stage_timing_result: dict[str, dict[str, dict[str, Any]]] = defaultdict(dict)
    for (session, stage, thread), count in stage_counts.items():
        scenario = str(sessions.get(session, {}).get("scenario", "unspecified"))
        key = f"{stage}@{thread}"
        stage_result[scenario][key] = stage_result[scenario].get(key, 0) + count
        durations = stage_durations.get((session, stage, thread), [])
        if durations:
            target = stage_timing_result[scenario].setdefault(key, [])
            target.extend(durations)

    operation_details = []
    for (session, operation_id), operation in sorted(operations.items()):
        if operation.get("received_ns") is None:
            continue
        session_info = sessions.get(session, {})
        end = operation.get("end", {})
        timeline = sorted(operation.get("timeline", []), key=lambda item: (item["start_ns"], item["end_ns"]))
        operation_details.append({
            "session": session,
            "scenario": session_info.get("scenario", "unspecified"),
            "op": operation_id,
            "kind": operation.get("kind", "unknown"),
            "input": operation.get("input", "unknown"),
            "outcome": end.get("outcome", "incomplete"),
            "operation_age_ns": end.get("operation_age_ns"),
            "timeline": timeline,
        })

    return {
        "schema": 1,
        "sessions": sessions,
        "groups": summaries,
        "stage_counts": {scenario: dict(sorted(counts.items()))
                         for scenario, counts in sorted(stage_result.items())},
        "stage_timings": {
            scenario: {stage: metric_summary(values) for stage, values in sorted(timings.items())}
            for scenario, timings in sorted(stage_timing_result.items())
        },
        "diagnostics": dict(sorted(diagnostics.items())),
        "operations": operation_details,
    }


def write_new_text(path: Path, text: str) -> None:
    with path.open("x", encoding="utf-8", newline="") as output:
        output.write(text)


def csv_text(summary: dict[str, Any]) -> str:
    from io import StringIO

    stream = StringIO(newline="")
    fields = [
        "scenario", "kind", "direction", "collection_format", "operations", "success",
        "boundary", "ignored_busy", "coalesced", "replaced_by_newer", "cancelled",
        "error_or_unavailable", "timeout", "shutdown", "incomplete",
        "command_to_first_qt_paint_n",
        "command_to_first_qt_paint_p50_ms", "command_to_first_qt_paint_p95_ms",
        "image_set_to_first_qt_paint_p50_ms", "image_set_to_first_qt_paint_p95_ms",
        "native_presentation",
    ]
    writer = csv.DictWriter(stream, fieldnames=fields)
    writer.writeheader()
    for group in summary["groups"]:
        latency = group["command_to_first_qt_paint"]
        image_set = group["image_set_to_first_qt_paint"]
        outcomes = group["outcomes"]
        writer.writerow({
            "scenario": group["scenario"],
            "kind": group["kind"],
            "direction": group["direction"],
            "collection_format": group["collection_format"],
            "operations": group["operations"],
            "success": outcomes.get("success", 0),
            "boundary": outcomes.get("boundary", 0),
            "ignored_busy": outcomes.get("ignored_busy", 0),
            "coalesced": outcomes.get("coalesced", 0),
            "replaced_by_newer": outcomes.get("replaced_by_newer", 0),
            "cancelled": sum(count for name, count in outcomes.items()
                             if name.startswith("cancelled")),
            "error_or_unavailable": sum(count for name, count in outcomes.items()
                                         if name in {"error", "unavailable",
                                                     "skipped_or_failed_candidate"}),
            "timeout": outcomes.get("timeout", 0),
            "shutdown": outcomes.get("shutdown", 0),
            "incomplete": outcomes.get("incomplete", 0),
            "command_to_first_qt_paint_n": latency["n"],
            "command_to_first_qt_paint_p50_ms": latency["p50_ms"],
            "command_to_first_qt_paint_p95_ms": latency["p95_ms"],
            "image_set_to_first_qt_paint_p50_ms": image_set["p50_ms"],
            "image_set_to_first_qt_paint_p95_ms": image_set["p95_ms"],
            "native_presentation": "unmeasured",
        })
    return stream.getvalue()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jsonl", type=Path, help="User-selected local JSONL trace file")
    parser.add_argument("--csv", type=Path, help="Write a new CSV summary file")
    parser.add_argument("--json", type=Path, help="Write a new JSON summary file")
    args = parser.parse_args()
    try:
        records, read_diagnostics = read_jsonl(args.jsonl)
        result = summarize(records, read_diagnostics)
        csv_output = csv_text(result)
        if args.csv:
            write_new_text(args.csv, csv_output)
        if args.json:
            write_new_text(args.json, json.dumps(result, indent=2, sort_keys=True) + "\n")
        if not args.csv and not args.json:
            sys.stdout.write(csv_output)
            print("\nStage counts:")
            print(json.dumps(result["stage_counts"], indent=2, sort_keys=True))
            print("Diagnostics:")
            print(json.dumps(result["diagnostics"], indent=2, sort_keys=True))
    except (OSError, ValueError) as error:
        print(f"Trace summary failed ({type(error).__name__}); check the selected local input/output files.",
              file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

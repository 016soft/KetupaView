#!/usr/bin/env python3
"""Synthetic-only stdlib unit tests for the offline navigation trace analyzer."""

import importlib.util
import json
import pathlib
import sys
import tempfile
import unittest


def load_analyzer(path: pathlib.Path):
    spec = importlib.util.spec_from_file_location("navigation_trace_summary", path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


class TraceSummaryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.analyzer = load_analyzer(pathlib.Path(sys.argv[1]))

    def test_percentile_interpolation_and_empty_samples(self):
        self.assertEqual(self.analyzer.percentile([], 95), None)
        self.assertEqual(self.analyzer.percentile([1.0, 2.0, 3.0], 50), 2.0)
        self.assertAlmostEqual(self.analyzer.percentile([1.0, 2.0, 3.0], 95), 2.9)

    def test_schema_outcomes_stages_and_truncated_tail(self):
        source = pathlib.Path(tempfile.mkdtemp()) / "synthetic.jsonl"
        records = [
            {"schema": 1, "record": "session_start", "session": "S", "scenario": "test_local",
             "os": "linux", "qt": "6.12"},
            {"schema": 1, "record": "event", "session": "S", "op": 1, "t_ns": 10,
             "stage": "command_received", "kind": "next_collection", "input": "keyboard",
             "thread": "gui", "duration_ns": 0},
            {"schema": 1, "record": "event", "session": "S", "op": 1, "t_ns": 30,
             "stage": "canvas_image_set", "thread": "gui", "duration_ns": 0},
            {"schema": 1, "record": "event", "session": "S", "op": 1, "t_ns": 40,
             "stage": "first_paint", "thread": "gui", "duration_ns": 10},
            {"schema": 1, "record": "operation_end", "session": "S", "op": 1,
             "kind": "next_collection", "input": "keyboard", "outcome": "success",
             "command_to_image_set_ns": 20, "command_to_first_qt_paint_ns": 30,
             "image_set_to_first_qt_paint_ns": 10,
             "in_process_cache_state": "cold_or_miss_observed"},
            {"schema": 1, "record": "event", "session": "S", "op": 2, "t_ns": 50,
             "stage": "command_received", "kind": "next_collection", "input": "mouse",
             "thread": "gui", "duration_ns": 0},
            {"schema": 1, "record": "operation_end", "session": "S", "op": 2,
             "kind": "next_collection", "input": "mouse", "outcome": "ignored_busy"},
            {"schema": 1, "record": "operation_end", "session": "S", "op": 3,
             "kind": "next_collection", "input": "context_menu", "outcome": "incomplete"},
            {"schema": 1, "record": "session_end", "session": "S", "t_ns": 60,
             "dropped_events": 1, "incomplete_operations": 1, "duplicate_completions": 0,
             "queue_watermark": 10, "writer_errors": 0},
        ]
        source.write_bytes(b"".join(json.dumps(item).encode() + b"\n" for item in records) +
                           b'{"schema":1,"record":"event"')
        parsed, read_diagnostics = self.analyzer.read_jsonl(source)
        summary = self.analyzer.summarize(parsed, read_diagnostics)
        self.assertEqual(summary["diagnostics"]["truncated_final_line_ignored"], 1)
        self.assertEqual(summary["diagnostics"]["dropped_events"], 1)
        group = summary["groups"][0]
        self.assertEqual(group["operations"], 3)
        self.assertEqual(group["outcomes"]["ignored_busy"], 1)
        self.assertEqual(group["outcomes"]["incomplete"], 1)
        self.assertEqual(group["command_to_first_qt_paint"]["n"], 1)
        self.assertEqual(group["command_to_first_qt_paint"]["p50_ms"], 0.00003)
        self.assertIn("first_paint@gui", summary["stage_counts"]["test_local"])
        output_csv = self.analyzer.csv_text(summary)
        self.assertIn("native_presentation", output_csv)
        self.assertIn("ignored_busy", output_csv)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)

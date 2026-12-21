#!/usr/bin/env python3
"""Tests for scripts/check-file-sizes.py's rules on synthetic source trees."""

from pathlib import Path
import importlib.util
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parent.parent / "scripts" / "check-file-sizes.py"
spec = importlib.util.spec_from_file_location("check_file_sizes", SCRIPT)
check_file_sizes = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check_file_sizes)
LIMIT = check_file_sizes.LIMIT


def entry(maximum, reason="kept whole", planned_split="split later"):
    return {"max": maximum, "reason": reason, "planned_split": planned_split}


class FileSizeCheckTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        (self.root / "src").mkdir()

    def tearDown(self):
        self.directory.cleanup()

    def write(self, name, lines):
        path = self.root / "src" / name
        path.write_text("x\n" * lines, encoding="utf-8")

    def check(self, allowed=None):
        return check_file_sizes.check(self.root, allowed or {})

    def test_small_files_pass_silently(self):
        self.write("small.cpp", 100)
        self.assertEqual(self.check(), ([], []))

    def test_file_over_the_limit_fails(self):
        self.write("large.cpp", LIMIT + 1)
        errors, _ = self.check()
        self.assertEqual(len(errors), 1)

    def test_file_near_the_limit_is_noticed_not_failed(self):
        self.write("near.cpp", LIMIT - 2)
        errors, notices = self.check()
        self.assertEqual(errors, [])
        self.assertEqual(len(notices), 1)
        self.assertIn("near the", notices[0])

    def test_allow_listed_file_within_its_maximum_passes(self):
        self.write("root.cpp", LIMIT + 50)
        errors, notices = self.check({"src/root.cpp": entry(LIMIT + 50)})
        self.assertEqual(errors, [])
        self.assertEqual(len(notices), 1)

    def test_allow_listed_file_past_its_maximum_fails(self):
        self.write("root.cpp", LIMIT + 51)
        errors, _ = self.check({"src/root.cpp": entry(LIMIT + 50)})
        self.assertEqual(len(errors), 1)

    def test_shrunk_file_asks_to_lower_the_maximum(self):
        self.write("root.cpp", LIMIT + 10)
        errors, notices = self.check({"src/root.cpp": entry(LIMIT + 50)})
        self.assertEqual(errors, [])
        self.assertIn(f"lower the maximum to {LIMIT + 10}", notices[0])

    def test_entry_without_reason_or_planned_split_fails(self):
        self.write("root.cpp", LIMIT + 10)
        errors, _ = self.check({"src/root.cpp": entry(LIMIT + 10, reason="")})
        self.assertTrue(any("'reason'" in error for error in errors))
        errors, _ = self.check({"src/root.cpp": entry(LIMIT + 10, planned_split="")})
        self.assertTrue(any("'planned_split'" in error for error in errors))

    def test_stale_entry_fails(self):
        self.write("root.cpp", LIMIT)
        errors, _ = self.check({"src/root.cpp": entry(LIMIT + 50)})
        self.assertTrue(any("remove its allow-list entry" in error for error in errors))
        errors, _ = self.check({"src/missing.cpp": entry(LIMIT + 50)})
        self.assertTrue(any("missing" in error for error in errors))

    def test_repository_passes(self):
        root = SCRIPT.parent.parent
        errors, _ = check_file_sizes.check(root, check_file_sizes.ALLOWED)
        self.assertEqual(errors, [])


if __name__ == "__main__":
    sys.exit(unittest.main())

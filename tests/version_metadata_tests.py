"""Exercise release identity generation without a Qt SDK or a project build."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class VersionMetadataTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="case-", dir=WORK_DIR)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.source = self.root / "source"
        self.source.mkdir()
        self.output = self.root / "build" / "ketupaview-version.json"
        self.git_env = os.environ.copy()
        self.git_env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)

    def generate(self, version="0.1.0", *, source=None, succeeds=True):
        result = subprocess.run(
            [CMAKE, f"-DKETUPAVIEW_VERSION_SOURCE_DIR={source or self.source}",
             f"-DKETUPAVIEW_VERSION_OUTPUT={self.output}",
             f"-DKETUPAVIEW_VERSION_VALUE={version}", "-P", str(MODULE)],
            capture_output=True, text=True, env=self.git_env,
        )
        if succeeds:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return json.loads(self.output.read_text(encoding="utf-8"))
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        return None

    def git(self, *arguments):
        if not GIT:
            self.skipTest("Git is not installed")
        result = subprocess.run(
            [GIT, "-C", str(self.source), "-c", "user.name=Version tests",
             "-c", "user.email=version-tests@example.invalid", "-c", "commit.gpgsign=false",
             *arguments],
            capture_output=True, text=True, env=self.git_env,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.strip()

    def initialize_checkout(self):
        self.git("init", "--quiet")
        (self.source / "tracked.txt").write_text("original\n", encoding="utf-8")
        (self.source / ".gitignore").write_text("ignored/\n", encoding="utf-8")
        self.git("add", "tracked.txt", ".gitignore")
        self.git("commit", "--quiet", "-m", "Initial fixture")
        return self.git("rev-parse", "HEAD")

    def test_archive_build_has_version_without_a_git_identity(self):
        self.assertEqual(self.generate(), {
            "schema_version": 1, "version": "0.1.0",
            "source_commit": "", "source_dirty": False,
        })

    def test_clean_checkout_uses_exact_commit(self):
        commit = self.initialize_checkout()
        metadata = self.generate()
        self.assertEqual(metadata["source_commit"], commit)
        self.assertIs(metadata["source_dirty"], False)

    def test_tracked_and_untracked_changes_mark_development_builds_dirty(self):
        self.initialize_checkout()
        tracked = self.source / "tracked.txt"
        tracked.write_text("changed\n", encoding="utf-8")
        self.assertIs(self.generate()["source_dirty"], True)
        tracked.write_text("original\n", encoding="utf-8")
        (self.source / "untracked.txt").write_text("new\n", encoding="utf-8")
        self.assertIs(self.generate()["source_dirty"], True)

    def test_ignored_build_files_do_not_mark_source_dirty(self):
        self.initialize_checkout()
        ignored = self.source / "ignored"
        ignored.mkdir()
        (ignored / "output.txt").write_text("build output\n", encoding="utf-8")
        self.assertIs(self.generate()["source_dirty"], False)

    def test_refresh_records_new_commit_without_reconfiguring(self):
        first_commit = self.initialize_checkout()
        self.assertEqual(self.generate()["source_commit"], first_commit)
        (self.source / "tracked.txt").write_text("new revision\n", encoding="utf-8")
        self.git("add", "tracked.txt")
        self.git("commit", "--quiet", "-m", "Second fixture revision")
        metadata = self.generate()
        self.assertNotEqual(metadata["source_commit"], first_commit)
        self.assertEqual(metadata["source_commit"], self.git("rev-parse", "HEAD"))
        self.assertIs(metadata["source_dirty"], False)

    def test_unchanged_metadata_preserves_timestamp(self):
        self.generate()
        timestamp = self.output.stat().st_mtime_ns
        self.generate()
        self.assertEqual(self.output.stat().st_mtime_ns, timestamp)

    def test_invalid_or_non_windows_versions_are_rejected(self):
        for version in ("0.1", "v0.1.0", "01.1.0", "0.01.0", "0.1.00",
                        "0.1.0-rc.1", "0.1.0+build", "0.1.65536", "999999999999.1.0"):
            with self.subTest(version=version):
                self.generate(version, succeeds=False)
                self.assertFalse(self.output.exists())
        self.assertEqual(self.generate("65535.65535.65535")["version"], "65535.65535.65535")

    def test_nested_archive_does_not_inherit_parent_checkout_identity(self):
        self.initialize_checkout()
        archive = self.source / "extracted-archive"
        archive.mkdir()
        metadata = self.generate(source=archive)
        self.assertEqual(metadata["source_commit"], "")
        self.assertIs(metadata["source_dirty"], False)

    def test_worktree_git_file_is_supported(self):
        commit = self.initialize_checkout()
        worktree = self.root / "worktree"
        # Ubuntu 18.04 Git does not support --quiet for worktree add.
        self.git("worktree", "add", "--detach", str(worktree), "HEAD")
        self.assertTrue((worktree / ".git").is_file())
        metadata = self.generate(source=worktree)
        self.assertEqual(metadata["source_commit"], commit)
        self.assertIs(metadata["source_dirty"], False)

    def test_broken_checkout_is_not_misidentified_as_a_source_archive(self):
        (self.source / ".git").write_text("gitdir: missing\n", encoding="utf-8")
        self.generate(succeeds=False)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--module", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True)
    arguments = parser.parse_args()
    CMAKE = arguments.cmake
    MODULE = arguments.module.resolve()
    WORK_DIR = arguments.work_dir.resolve()
    WORK_DIR.mkdir(parents=True, exist_ok=True)
    GIT = shutil.which("git")
    unittest.main(argv=[__file__], verbosity=2)

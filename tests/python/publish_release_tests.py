#!/usr/bin/env python3
"""Checks of scripts/publish-release.py that need no network and no GitHub CLI.

    python3 tests/python/publish_release_tests.py
"""

import copy
import importlib.util
import sys
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "publish-release.py"
spec = importlib.util.spec_from_file_location("publish_release", SCRIPT)
publish = importlib.util.module_from_spec(spec)
sys.modules["publish_release"] = publish
spec.loader.exec_module(publish)

RUN, COMMIT = "4242", "a" * 40


def manifest_for(package, digest):
    manifest = {
        "schema_version": 1, "application": "KetupaView", "version": "1.2.3",
        "source_commit": COMMIT, "source_dirty": False, "ci_commit": "c" * 40,
        "workflow_run_id": RUN, "workflow_run_attempt": 1, "package_kind": package.kind,
        "package": {"filename": package.ci_name, "sha256": digest, "size": 10},
    }
    if package.key == "windows-installer":
        manifest["installer_source_commit"] = COMMIT
        manifest["portable"] = {"sha256": "2" * 64, "source_commit": COMMIT, "workflow_run_id": RUN}
    return manifest


def good_build():
    digests = {package.key: str(index + 1) * 64 for index, package in enumerate(publish.PACKAGES)}
    return {package.key: manifest_for(package, digests[package.key]) for package in publish.PACKAGES}


class PublishReleaseTests(unittest.TestCase):
    def check(self, package, manifest):
        checksums = {package.ci_name: manifest["package"]["sha256"]}
        publish.check_manifest(package, manifest, checksums, RUN, 1)

    def test_a_consistent_build_passes(self):
        manifests = good_build()
        for package in publish.PACKAGES:
            self.check(package, manifests[package.key])
        self.assertEqual(publish.check_consistency(manifests), ("1.2.3", COMMIT))

    def test_each_broken_record_is_refused(self):
        package = publish.PACKAGES[2]
        changes = {
            "source_dirty": True, "workflow_run_id": "1", "workflow_run_attempt": 2, "version": "1.2",
            "package_kind": "windows-portable", "application": "Other", "source_commit": "abc", "schema_version": 2,
        }
        for field, value in changes.items():
            manifest = copy.deepcopy(good_build()[package.key])
            manifest[field] = value
            with self.subTest(field=field), self.assertRaises(publish.PublishError):
                self.check(package, manifest)

    def test_checksum_file_must_agree_with_the_manifest(self):
        package = publish.PACKAGES[0]
        manifest = good_build()[package.key]
        with self.assertRaises(publish.PublishError):
            publish.check_manifest(package, manifest, {package.ci_name: "f" * 64}, RUN, 1)

    def test_mixed_commits_and_foreign_portable_are_refused(self):
        manifests = good_build()
        manifests["linux-flatpak"]["source_commit"] = "b" * 40
        with self.assertRaises(publish.PublishError):
            publish.check_consistency(manifests)
        manifests = good_build()
        manifests["windows-installer"]["portable"]["sha256"] = "9" * 64
        with self.assertRaises(publish.PublishError):
            publish.check_consistency(manifests)

    def test_checksum_parsing_accepts_bom_and_binary_marker(self):
        text = "﻿" + "A" * 64 + "  one.zip\n" + "b" * 64 + " *two.exe\n\n"
        self.assertEqual(publish.parse_checksums(text), {"one.zip": "a" * 64, "two.exe": "b" * 64})

    def test_release_names_are_unique_and_versioned(self):
        names = [package.release_name.format(version="1.2.3") for package in publish.PACKAGES]
        self.assertEqual(len(set(names)), len(names))
        self.assertTrue(all(name.startswith("KetupaView-1.2.3-") for name in names))

    def test_notes_put_the_changelog_above_the_website_cut(self):
        files = [(package, "0" * 64) for package in publish.PACKAGES]
        notes = publish.build_notes("1.2.3", COMMIT, RUN, 1, "## What's Changed\n\n- x", files)
        changelog, _, build = notes.partition(publish.BUILD_INFO_MARKER)
        self.assertIn("- x", changelog)
        self.assertNotIn("SHA-256", changelog)
        self.assertIn("KetupaView-1.2.3-Linux-x86_64-Legacy.AppImage", build)

    def test_selection_and_run_id_validation(self):
        self.assertEqual(len(publish.select_packages(["linux-flatpak"])), len(publish.PACKAGES) - 1)
        with self.assertRaises(publish.PublishError):
            publish.select_packages(list(publish.PACKAGE_KEYS))
        with self.assertRaises(publish.PublishError):
            publish.ci_tag("12; rm", 1)
        self.assertEqual(publish.ci_tag("12", 2), "ci-run-12-attempt-2")


if __name__ == "__main__":
    unittest.main()

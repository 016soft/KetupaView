#!/usr/bin/env python3
"""Tests for packaging/third-party/generate-notices.py with small fixtures.

Usage: third_party_notices_tests.py <path to generate-notices.py>
"""
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

GENERATOR = Path(sys.argv.pop(1) if len(sys.argv) > 1 else
                 Path(__file__).resolve().parents[1] / "packaging/third-party/generate-notices.py")
spec = importlib.util.spec_from_file_location("generate_notices", GENERATOR)
notices = importlib.util.module_from_spec(spec)
sys.modules["generate_notices"] = notices  # dataclasses look the module up
spec.loader.exec_module(notices)

QT_COMMERCIAL_OR_LGPL = "LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only"


def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


class Fixture:
    """A minimal package, Qt SBOMs, vcpkg share, KDE licences and texts."""

    def __init__(self, root: Path):
        self.root = root
        self.package = root / "package"
        for name in ("Qt6Core.dll", "imageformats/qjpeg.dll", "avcodec-63.dll", "zip.dll",
                     "ketupaview_video.dll",
                     "ketupaview.exe", "README.txt"):
            write(self.package / name, "")
        self.sboms = root / "sbom"
        write(self.sboms / "qtbase-6.12.0.spdx.json", json.dumps({"packages": [
            {"name": "Core", "versionInfo": "6.12.0", "licenseConcluded": QT_COMMERCIAL_OR_LGPL},
            {"name": "Core_Attribution_md5", "versionInfo": "unknown",
             "licenseConcluded": "CC0-1.0", "copyrightText": "Written by Colin Plumb in 1993."},
            {"name": "Test_Attribution_valgrind", "versionInfo": "3",
             "licenseConcluded": "BSD-4-Clause", "copyrightText": "valgrind authors"},
            {"name": "Bootstrap_Attribution_pcre2", "versionInfo": "10",
             "licenseConcluded": "BSD-3-Clause", "copyrightText": "pcre2 authors"},
        ]}))
        write(self.sboms / "qtmultimedia-6.12.0.spdx.json", json.dumps({"packages": [
            {"name": "FFmpeg", "versionInfo": "9.0.1", "licenseConcluded": "LGPL-2.1-or-later",
             "copyrightText": "Copyright (c) 2000-2023 the FFmpeg developers"},
        ]}))
        self.share = root / "share"
        write(self.share / "libzip/copyright", "Copyright (C) 1999-2020 Dieter Baron and Thomas Klausner\n")
        write(self.share / "libzip/vcpkg.spdx.json",
              json.dumps({"packages": [{"versionInfo": "1.11.4#1"}]}))
        self.kde = root / "kde"
        self.kde.mkdir()
        self.texts = root / "texts"
        for ident in ("CC0-1.0", "LGPL-2.1-or-later", "LGPL-3.0-only"):
            write(self.texts / f"{ident}.txt", f"Full text of {ident}.\n")
        self.manifest = root / "components.json"
        self.qt_choice = "GPL-3.0-only"
        self.write_manifest()

    def write_manifest(self, extra_files=(), extra_components=()):
        write(self.manifest, json.dumps({
            "qt": {"version": "6.12.0", "modules": ["qtbase", "qtmultimedia"],
                   "license": QT_COMMERCIAL_OR_LGPL, "license_choice": self.qt_choice,
                   "source": "https://qt.example/src",
                   "exclude_targets": ["Bootstrap", "Test"]},
            "components": [
                {"id": "ketupaview", "origin": "self"},
                {"id": "qt", "origin": "qt"},
                {"id": "ffmpeg", "origin": "qt-sbom", "sbom_name": "FFmpeg",
                 "source": "https://ffmpeg.example/ffmpeg-{version}.tar.xz"},
                {"id": "libzip", "origin": "vcpkg", "port": "libzip", "name": "libzip",
                 "license": "BSD-3-Clause", "source": "https://libzip.example/{version}"},
                {"id": "openssl", "origin": "vcpkg", "port": "openssl", "name": "OpenSSL",
                 "license": "Apache-2.0"},
                *extra_components,
            ],
            "windows_files": [
                {"pattern": "ketupaview_video\\.dll", "component": "ketupaview"},
                {"pattern": "Qt6[A-Za-z0-9]+\\.dll", "component": "qt"},
                {"pattern": "imageformats/q[a-z0-9]+\\.dll", "component": "qt"},
                {"pattern": "avcodec-[0-9]+\\.dll", "component": "ffmpeg"},
                {"pattern": "zip\\.dll", "component": "libzip"},
                *extra_files,
            ],
        }))

    def run(self, output_name="NOTICES.txt", existing=("GPL-3.0-only=LICENSE.txt",), versions=()):
        output = self.root / output_name
        args = ["--manifest", str(self.manifest), "--package-dir", str(self.package),
                "--qt-sbom-dir", str(self.sboms), "--vcpkg-share", str(self.share),
                "--kde-licenses", str(self.kde), "--license-texts", str(self.texts),
                "--output", str(output)]
        for item in existing:
            args += ["--existing-license", item]
        for item in versions:
            args += ["--component-version", item]
        status = notices.main(args)
        return status, (output.read_text(encoding="utf-8") if output.exists() else "")


class LicenceChoiceTests(unittest.TestCase):
    def test_qt_is_distributed_under_the_lgpl(self):
        self.assertEqual(notices.chosen_licence(QT_COMMERCIAL_OR_LGPL),
                         ("LGPL-3.0-only", ["LGPL-3.0-only"]))

    def test_permissive_option_wins_over_gpl(self):
        self.assertEqual(notices.chosen_licence("FTL OR GPL-2.0-only")[0], "FTL")
        self.assertEqual(notices.chosen_licence("BSD-3-Clause OR GPL-2.0-only")[0], "BSD-3-Clause")

    def test_first_acceptable_option_and_nested_expressions(self):
        self.assertEqual(notices.chosen_licence("LGPL-2.1-only OR CDDL-1.0")[0], "LGPL-2.1-only")
        rendered, ids = notices.chosen_licence("MIT AND (CC0-1.0 OR Apache-2.0)")
        self.assertEqual(rendered, "MIT AND CC0-1.0")
        self.assertEqual(ids, ["MIT", "CC0-1.0"])
        self.assertEqual(notices.chosen_licence("GPL-2.0-only WITH Linux-syscall-note")[1],
                         ["GPL-2.0-only", "Linux-syscall-note"])

    def test_missing_expression_is_an_error(self):
        with self.assertRaises(notices.NoticeError):
            notices.chosen_licence("NOASSERTION")


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.fixture = Fixture(Path(self.temp.name))

    def tearDown(self):
        self.temp.cleanup()

    def test_notice_covers_shipped_components_only(self):
        status, text = self.fixture.run()
        self.assertEqual(status, 0)
        self.assertIn("1. Qt 6.12.0\n   Licence: GPL-3.0-only", text)
        self.assertIn("Source: https://ffmpeg.example/ffmpeg-9.0.1.tar.xz", text)
        self.assertIn("libzip 1.11.4", text)  # vcpkg port revision dropped
        self.assertIn("Source: https://libzip.example/1.11.4", text)
        self.assertIn("Dieter Baron and Thomas Klausner", text)  # upstream notice verbatim
        self.assertNotIn("OpenSSL", text)  # listed, but no shipped DLL
        self.assertIn("Files: imageformats/qjpeg.dll, Qt6Core.dll", text)  # case-insensitive order
        self.assertNotIn("ketupaview_video.dll", text)  # KetupaView's own module

    def test_bundled_qt_code_skips_unshipped_targets(self):
        _, text = self.fixture.run()
        self.assertIn("* md5 unknown: CC0-1.0", text)
        self.assertNotIn("valgrind", text)
        self.assertNotIn("pcre2", text)

    def test_licence_texts_once_with_gpl3_referenced(self):
        _, text = self.fixture.run()
        self.assertNotIn("Full text of LGPL-3.0-only.", text)  # Qt uses GPL-3.0
        self.assertIn("Full text of LGPL-2.1-or-later.", text)
        self.assertIn("GPL-3.0-only: see the file LICENSE.txt in this package.", text)

    def test_qt_licence_choice_must_be_offered(self):
        self.fixture.qt_choice = "MIT"
        self.fixture.write_manifest()
        self.assertEqual(self.fixture.run()[0], 1)

    def test_unattributed_dll_fails(self):
        (self.fixture.package / "mystery.dll").write_text("")
        status, text = self.fixture.run()
        self.assertEqual(status, 1)
        self.assertEqual(text, "")

    def test_missing_licence_text_fails(self):
        status, _ = self.fixture.run(existing=())  # GPL-3.0 text no longer available
        self.assertEqual(status, 1)

    def test_refuses_to_overwrite(self):
        self.assertEqual(self.fixture.run("same.txt")[0], 0)
        self.assertEqual(self.fixture.run("same.txt")[0], 1)


class FixedComponentTests(unittest.TestCase):
    """The app-local Microsoft Visual C++ runtime: stated terms, no SPDX text."""

    RUNTIME = {"id": "msvc-runtime", "origin": "fixed", "name": "Microsoft Visual C++ Runtime",
               "license": "Microsoft Visual Studio license terms (Distributable Code)",
               "copyright": "Copyright (C) Microsoft Corporation."}
    PATTERN = {"pattern": "(vcruntime140(_1)?|msvcp140(_[a-z0-9_]+)?)\\.dll",
               "component": "msvc-runtime"}

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.fixture = Fixture(Path(self.temp.name))
        for name in ("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll"):
            write(self.fixture.package / name, "")
        self.fixture.write_manifest(extra_files=[self.PATTERN], extra_components=[self.RUNTIME])

    def tearDown(self):
        self.temp.cleanup()

    def test_runtime_is_listed_with_its_terms_and_version(self):
        status, text = self.fixture.run(versions=["msvc-runtime=14.50.35710.0"])
        self.assertEqual(status, 0)
        self.assertIn("Microsoft Visual C++ Runtime 14.50.35710.0\n"
                      "   Licence: Microsoft Visual Studio license terms (Distributable Code)", text)
        self.assertIn("Files: msvcp140.dll, vcruntime140.dll, vcruntime140_1.dll", text)
        self.assertIn("Copyright (C) Microsoft Corporation.", text)

    def test_shipped_runtime_without_version_fails(self):
        status, text = self.fixture.run()
        self.assertEqual(status, 1)
        self.assertEqual(text, "")


if __name__ == "__main__":
    unittest.main()

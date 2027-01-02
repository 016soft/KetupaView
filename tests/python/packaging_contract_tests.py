"""Static checks of the package build definitions in packaging/.

Builds of the Flatpak and the main AppImage need tools this test does not
(flatpak-builder, Docker); this checks the rules those builds rely on, and
the AppStream metainfo every Linux package installs.
Usage: packaging_contract_tests.py <source root>
"""

import json
from pathlib import Path
import re
import struct
import sys
import unittest
from xml.etree import ElementTree

ROOT = Path(sys.argv.pop(1) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2])
APP_ID = "com.ketupaview.KetupaView"
ICON = "/app/share/icons/hicolor/{}/apps/com.ketupaview.KetupaView.png"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class FlatpakManifestTests(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads(read(f"packaging/flatpak/{APP_ID}.json"))
        self.application = self.manifest["modules"][-1]
        self.commands = "\n".join(self.application["build-commands"])

    def test_kde_qt_6_11_stable_runtime_and_identity(self):
        manifest = self.manifest
        self.assertEqual(manifest["id"], APP_ID)
        self.assertEqual(manifest["runtime"], "org.kde.Platform")
        self.assertEqual(manifest["sdk"], "org.kde.Sdk")
        # Qt 6.11 is the minimum because of this runtime (AGENTS.md).
        self.assertEqual(manifest["runtime-version"], "6.11")
        self.assertEqual(manifest["command"], "ketupaview")
        # The application writes host menu entries that start this exact ID.
        self.assertIn(f'"{APP_ID}"', read("src/platform/os_integration/linux_owned_files.h"))

    def test_sandbox_permissions_stay_narrow(self):
        arguments = self.manifest["finish-args"]
        # Read-only host access: a viewer must list the folder of the opened
        # file. Host menu entries only in their own XDG data folders.
        # Network only for the update check (src/update/).
        for required in ("--share=network",
                         "--filesystem=host:ro",
                         "--filesystem=xdg-data/kio/servicemenus:create",
                         "--filesystem=xdg-data/nautilus/scripts:create",
                         "--filesystem=xdg-data/nemo/actions:create",
                         "--filesystem=xdg-config/caja/scripts:create",
                         "--system-talk-name=org.freedesktop.UDisks2"):
            with self.subTest(required=required):
                self.assertIn(required, arguments)
        for forbidden in ("--filesystem=host", "--filesystem=host:rw", "--filesystem=home",
                          "--filesystem=home:rw", "--filesystem=xdg-data:create",
                          "--filesystem=xdg-config", "--filesystem=xdg-config:create",
                          "--talk-name=org.freedesktop.Flatpak",
                          "--socket=x11", "--socket=system-bus", "--socket=session-bus"):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden, arguments)

    def test_dependencies_are_pinned_git_commits_without_encoders(self):
        modules = self.manifest["modules"]
        self.assertEqual([module["name"] for module in modules],
                         ["openjpeg", "libraw", "libzip", "libde265", "libheif",
                          "kimageformats", "ketupaview"])
        for module in modules[:-1]:
            for source in module["sources"]:
                with self.subTest(module=module["name"]):
                    self.assertEqual(source["type"], "git")
                    self.assertRegex(source["commit"], r"^[0-9a-f]{40}$")
        heif = next(m for m in modules if m["name"] == "libheif")["config-opts"]
        for option in ("-DWITH_X265=OFF", "-DWITH_AOM_ENCODER=OFF", "-DWITH_LIBDE265=ON"):
            self.assertIn(option, heif)

    def test_application_is_this_checkout_without_build_output(self):
        source, = self.application["sources"]
        self.assertEqual(source["type"], "dir")
        self.assertEqual((ROOT / "packaging/flatpak" / source["path"]).resolve(), ROOT.resolve())
        for skipped in (".git", "build", "release", ".flatpak-builder"):
            self.assertIn(skipped, source["skip"])
        # The commit and codec extension are injected by the build scripts.
        self.assertNotIn("build-options", self.application)

    def test_application_is_a_full_feature_tested_build(self):
        for required in ("KETUPAVIEW_DEPENDENCY_PROVIDER=SYSTEM",
                         "KETUPAVIEW_USE_RUNTIME_IMAGEFORMATS=ON",
                         "KETUPAVIEW_ENABLE_VIDEO=ON",
                         "KETUPAVIEW_ENABLE_ARCHIVES=ON",
                         "KETUPAVIEW_REQUIRE_ARCHIVES=ON",
                         "-DKETUPAVIEW_FLATPAK_CODEC_EXTENSION=$KETUPAVIEW_FLATPAK_CODEC_EXTENSION",
                         "ctest --test-dir", "ketupaview_os_integration_tests",
                         "cmake --install", f"{APP_ID}.desktop",
                         f"/app/share/licenses/{APP_ID}/LICENSE.txt",
                         "test -s /app/lib/ketupaview_video.so"):
            with self.subTest(required=required):
                self.assertIn(required, self.commands)
        self.assertLess(self.commands.index("ctest --test-dir"),
                        self.commands.index("cmake --install"))

    def test_published_package_carries_no_test_helpers(self):
        for test_only in ("test-fixtures", "ketupaview-qt-video-tests",
                          "ketupaview-video-module-tests", "/app/libexec"):
            with self.subTest(test_only=test_only):
                self.assertNotIn(test_only, self.commands)

    def test_exported_icons(self):
        # Flatpak refuses to export icons larger than 512x512.
        self.assertIn("rm -f " + ICON.format("1024x1024"), self.commands)
        self.assertIn("test -s " + ICON.format("512x512"), self.commands)
        self.assertLess(self.commands.index("-name ketupaview.png"),
                        self.commands.index("rm -f " + ICON.format("1024x1024")))


class FlatpakBuildScriptTests(unittest.TestCase):
    def test_runtime_and_codec_extension_follow_the_manifest(self):
        script = read("packaging/flatpak/build-flatpak.sh")
        for required in ('["runtime-version"]', "org.kde.Sdk//$runtime_branch",
                         "[Extension org.freedesktop.Platform.codecs-extra]",
                         'environment["KETUPAVIEW_FLATPAK_CODEC_EXTENSION"]',
                         'environment["KETUPAVIEW_SOURCE_COMMIT"]',
                         '--runtime-repo="$remote_url"', "Refusing to reuse"):
            with self.subTest(required=required):
                self.assertIn(required, script)
        # The runtime branch is named only in the manifest.
        self.assertNotIn("6.11", script)


class MainAppImageTests(unittest.TestCase):
    FOLDER = "packaging/linux/ubuntu24.04"

    def test_builder_is_ubuntu_24_04_with_the_official_qt_sdk(self):
        dockerfile = read(f"{self.FOLDER}/Dockerfile")
        self.assertIn("FROM ubuntu:24.04 AS qt-sdk", dockerfile)
        self.assertIn("FROM qt-sdk AS appimage-builder", dockerfile)
        self.assertIn("aqt install-qt linux desktop 6.12.0 linux_gcc_64", dockerfile)
        self.assertIn("-m qtimageformats qtmultimedia", dockerfile)
        self.assertIn('--base "${QT_ARCHIVE_MIRROR}"', dockerfile)
        self.assertIn("COPY check-qt-sdk.sh", dockerfile)
        build = read(f"{self.FOLDER}/build-appimage-in-container.sh")
        self.assertIn("--preset linux-system-release", build)
        self.assertIn("KETUPAVIEW_DEPENDENCY_PROVIDER:STRING=SYSTEM", build)
        self.assertIn("packaging/linux/build-appimage.sh --require-video", build)

    def test_no_conda_or_vcpkg(self):
        for name in ("Dockerfile", "build-appimage-in-container.sh", "check-qt-sdk.sh", "build.sh"):
            instructions = "\n".join(line for line in read(f"{self.FOLDER}/{name}").splitlines()
                                     if not line.lstrip().startswith("#"))
            with self.subTest(name=name):
                for forbidden in ("micromamba", "conda", "vcpkg", "VCPKG"):
                    self.assertNotIn(forbidden, instructions)

    def test_only_lgpl_ffmpeg_and_no_encoders(self):
        self.assertIn("is not an LGPL build", read(f"{self.FOLDER}/check-qt-sdk.sh"))
        build = read(f"{self.FOLDER}/build-appimage-in-container.sh")
        self.assertIn("is not an LGPL build", build)
        self.assertIn("libx265", build)

    def test_tools_come_only_from_the_lock(self):
        download = read("packaging/linux/download-appimage-tools.sh")
        self.assertIn("appimage-tools.lock", download)
        self.assertIn("sha256sum --check --status", download)
        self.assertNotIn("api.github.com", download)
        self.assertIn("download-appimage-tools.sh", read(f"{self.FOLDER}/build.sh"))


class WindowsPackagingTests(unittest.TestCase):
    def test_portable_zip_uses_forward_slashes_and_checks_entries(self):
        script = read("packaging/windows/new-portable-zip.ps1")
        self.assertIn(".Replace('\\', '/')", script)
        self.assertIn("$_.Contains('\\')", script)
        self.assertIn("Refusing to overwrite", script)

    def test_tool_pins(self):
        requirements = read("packaging/windows/requirements-tools.txt")
        self.assertIn("cmake==3.31.10", requirements)
        self.assertIn("ninja==", requirements)
        self.assertIn("aqtinstall", requirements)


class AppStreamMetainfoTests(unittest.TestCase):
    """The AppStream file that software centres and Flathub read."""

    PATH = f"packaging/linux/{APP_ID}.metainfo.xml"

    def setUp(self):
        self.component = ElementTree.parse(ROOT / self.PATH).getroot()

    def test_identity_matches_the_packages(self):
        component = self.component
        self.assertEqual(component.get("type"), "desktop-application")
        self.assertEqual(component.findtext("id"), APP_ID)
        self.assertEqual(component.findtext("metadata_license"), "CC0-1.0")
        self.assertEqual(component.findtext("project_license"), "GPL-3.0-only")
        self.assertIn("GPL-3.0-only", read("README.md"))
        # Native installs and the AppImage ship ketupaview.desktop, generated
        # from its template; the Flatpak renames the launchable together with
        # the desktop file.
        self.assertEqual(component.findtext("launchable[@type='desktop-id']"), "ketupaview.desktop")
        self.assertTrue((ROOT / "packaging/linux/ketupaview.desktop.in").is_file())
        self.assertEqual(component.findtext("provides/binary"), "ketupaview")

    def test_every_package_installs_it(self):
        self.assertIn(f"packaging/linux/{APP_ID}.metainfo.xml", read("cmake/KetupaViewInstall.cmake"))
        self.assertIn('"${CMAKE_INSTALL_DATADIR}/metainfo"', read("cmake/KetupaViewInstall.cmake"))
        appimage = read("packaging/linux/build-appimage.sh")
        self.assertIn(f'packaging/linux/{APP_ID}.metainfo.xml" \\\n    "${{appdir}}/usr/share/metainfo/"',
                      appimage)
        manifest = json.loads(read(f"packaging/flatpak/{APP_ID}.json"))
        commands = manifest["modules"][-1]["build-commands"]
        metainfo = f"/app/share/metainfo/{APP_ID}.metainfo.xml"
        flatpak_launchable = f'<launchable type="desktop-id">{APP_ID}.desktop</launchable>'
        rename = next(index for index, command in enumerate(commands)
                      if command.startswith("sed -i") and metainfo in command)
        check = next(index for index, command in enumerate(commands)
                     if command.startswith("grep -Fq") and metainfo in command)
        self.assertIn(flatpak_launchable, commands[rename])
        self.assertIn(flatpak_launchable, commands[check])
        self.assertLess(commands.index("cmake --install _flatpak_build"), rename)
        self.assertLess(rename, check)

    def test_the_current_version_has_a_release_entry(self):
        match = re.search(r"^project\(KetupaView VERSION ([0-9.]+) ", read("CMakeLists.txt"), re.MULTILINE)
        self.assertIsNotNone(match)
        releases = self.component.findall("releases/release")
        versions = [tuple(int(part) for part in release.get("version").split(".")) for release in releases]
        dates = [release.get("date") for release in releases]
        self.assertIn(match.group(1), [release.get("version") for release in releases],
                      "add a <release> for the CMake version (scripts/new-version-tag.py does this)")
        self.assertEqual(versions, sorted(versions, reverse=True), "releases must be newest first")
        for date in dates:
            self.assertRegex(date, r"^\d{4}-\d{2}-\d{2}$")
        self.assertEqual(dates, sorted(dates, reverse=True))

    def test_screenshots_are_the_tracked_images(self):
        screenshots = self.component.findall("screenshots/screenshot")
        self.assertGreaterEqual(len(screenshots), 1)
        self.assertEqual([shot.get("type") for shot in screenshots].count("default"), 1)
        prefix = "https://raw.githubusercontent.com/016soft/KetupaView/main/"
        for shot in screenshots:
            image = shot.find("image")
            url = image.text.strip()
            with self.subTest(url=url):
                self.assertTrue(shot.findtext("caption"))
                self.assertTrue(url.startswith(prefix), url)
                path = ROOT / url[len(prefix):]
                self.assertTrue(path.is_file(), path)
                header = path.read_bytes()[:24]
                self.assertEqual(header[:8], b"\x89PNG\r\n\x1a\n")
                width, height = struct.unpack(">II", header[16:24])
                self.assertEqual((image.get("width"), image.get("height")), (str(width), str(height)))


def load_changelog_generator():
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "generate_changelog", ROOT / "scripts/generate-changelog.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ChangelogTests(unittest.TestCase):
    """CHANGELOG.md is generated from the metainfo release notes."""

    def test_changelog_matches_the_metainfo(self):
        generator = load_changelog_generator()
        expected = generator.changelog(read(AppStreamMetainfoTests.PATH))
        self.assertEqual(read("CHANGELOG.md"), expected,
                         "CHANGELOG.md is out of date: run python3 scripts/generate-changelog.py")

    def test_release_notes_become_markdown(self):
        generator = load_changelog_generator()
        text = generator.changelog(
            '<component><releases>'
            '<release version="1.1.0" date="2027-01-02"/>'
            '<release version="1.0.0" date="2027-01-01"><description>'
            '<p>Faster <em>and</em> safer, see\n   <code>--help</code>.</p>'
            '<ul><li>One</li><li>Two</li></ul><ol><li>A</li><li>B</li></ol>'
            '</description></release></releases></component>')
        sections = text.split("\n## ")
        self.assertTrue(sections[0].startswith("# Changelog\n"))
        self.assertEqual(sections[1], "1.1.0 (2027-01-02)\n\nNo release notes yet.\n")
        self.assertEqual(sections[2],
                         "1.0.0 (2027-01-01)\n\nFaster *and* safer, see `--help`.\n\n"
                         "- One\n- Two\n\n1. A\n2. B\n")

    def test_a_release_needs_a_version(self):
        generator = load_changelog_generator()
        with self.assertRaises(ValueError):
            generator.changelog('<component><releases><release date="2027-01-01"/>'
                                '</releases></component>')


if __name__ == "__main__":
    unittest.main()

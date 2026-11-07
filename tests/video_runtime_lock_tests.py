#!/usr/bin/env python3
"""Tests for scripts/check-video-runtime-lock.py and packaging/video-runtime.lock."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKER = ROOT / "scripts" / "check-video-runtime-lock.py"
LOCK = ROOT / "packaging" / "video-runtime.lock"
DIGEST = "0" * 63 + "1"


def run(lock, *arguments):
    return subprocess.run([sys.executable, "-I", str(CHECKER), str(lock), *arguments],
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          universal_newlines=True)


def pinned(text, platform="windows-x64"):
    values = {
        "status": "pinned", "mpv_version": "0.41.0", "ffmpeg_version": "8.0",
        "build_identity": "example-build-20260101", "archive_sha256": DIGEST,
        "build_recipe": "https://github.com/example/ci/blob/0123abc/build-libmpv.sh",
        "archive_url": "https://github.com/example/mpv/releases/download/2026-01-01/mpv-dev.7z",
        "library_sha256": DIGEST, "license": "GPL-2.0-or-later",
        "corresponding_source": "https://example.org/source.tar.xz", "notices": "COPYING",
    }
    lines = []
    for line in text.splitlines():
        prefix = platform + "."
        if line.startswith(prefix) and line.split("=", 1)[0][len(prefix):] in values:
            field = line.split("=", 1)[0][len(prefix):]
            line = "{}{}={}".format(prefix, field, values[field])
        lines.append(line)
    return "\n".join(lines) + "\n"


def main():
    original = LOCK.read_text(encoding="utf-8")
    failures = 0

    def case(description, text, expect_ok, *arguments):
        nonlocal failures
        with tempfile.TemporaryDirectory() as directory:
            lock = Path(directory) / "video-runtime.lock"
            lock.write_text(text, encoding="utf-8")
            result = run(lock, *arguments)
        ok = (result.returncode == 0) == expect_ok
        print("{}: {}".format("PASS" if ok else "FAIL", description))
        if not ok:
            print(result.stdout + result.stderr)
            failures += 1
        return result

    case("the tracked lock file is valid", original, True)
    case("an unresolved platform is not pinned", original, False,
         "--require-pinned", "windows-x64")
    case("a guessed value in an unresolved platform is rejected",
         original.replace("windows-x64.mpv_version=", "windows-x64.mpv_version=0.41.0"), False)
    case("a complete pinned platform is accepted", pinned(original), True,
         "--require-pinned", "windows-x64")
    result = case("a pinned value can be read", pinned(original), True,
                  "--get", "windows-x64.library_sha256")
    if result.stdout.strip() != DIGEST:
        print("FAIL: --get printed {!r}".format(result.stdout))
        failures += 1
    case("a mutable latest URL is rejected",
         pinned(original).replace("releases/download/2026-01-01", "releases/latest/download"),
         False)
    case("a missing field of a pinned platform is rejected",
         pinned(original).replace("windows-x64.license=GPL-2.0-or-later", "windows-x64.license="),
         False)
    case("an uppercase or short digest is rejected",
         pinned(original).replace("windows-x64.archive_sha256=" + DIGEST,
                                  "windows-x64.archive_sha256=" + DIGEST.upper()[1:]),
         False)
    case("a wrong library file name is rejected",
         original.replace("linux-x86_64.library_file=libmpv.so.2",
                          "linux-x86_64.library_file=libmpv.so.1"), False)
    case("an unknown key is rejected", original + "macos-arm64.status=unresolved\n", False)
    case("a duplicate key is rejected", original + "windows-x64.status=unresolved\n", False)
    case("a pinned platform without a build recipe is rejected",
         pinned(original).replace(
             "windows-x64.build_recipe=https://github.com/example/ci/blob/0123abc/build-libmpv.sh",
             "windows-x64.build_recipe="), False)
    case("a missing key is rejected", original.replace("linux-x86_64.notices=\n", ""), False)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

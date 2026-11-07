#!/usr/bin/env python3
"""Validate packaging/video-runtime.lock, and print values from it for CI.

    python3 scripts/check-video-runtime-lock.py                 # validate
    python3 scripts/check-video-runtime-lock.py --require-pinned windows-x64
    python3 scripts/check-video-runtime-lock.py --get windows-x64.archive_url

Rules (shared with the packagers, which read the same file):
  - `format=1` and exactly the platforms and fields below, each once;
  - `status` is `unresolved` or `pinned`;
  - an unresolved platform has every value empty except `library_file`, so no
    guessed version or digest can creep in;
  - a pinned platform has every value set, lowercase 64-digit SHA-256 values,
    and an immutable https URL (no "latest" or "continuous" release links).

Standard library only, compatible with Python 3.6 (Ubuntu 18.04).
"""

import argparse
import re
import sys
from pathlib import Path

PLATFORMS = {"windows-x64": "libmpv-2.dll", "linux-x86_64": "libmpv.so.2"}
FIELDS = (
    "status", "mpv_version", "ffmpeg_version", "build_identity", "build_recipe", "archive_url",
    "archive_sha256", "library_file", "library_sha256", "license",
    "corresponding_source", "notices",
)
SHA256 = re.compile(r"^[0-9a-f]{64}$")
MUTABLE_URL = re.compile(r"(/latest(/|$)|/continuous(/|$)|[?&#])", re.IGNORECASE)


def parse(path):
    values = {}
    errors = []
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "=" not in line:
            errors.append("line {}: expected key=value".format(number))
            continue
        key, value = (part.strip() for part in line.split("=", 1))
        if key in values:
            errors.append("line {}: duplicate key {}".format(number, key))
        values[key] = value
    return values, errors


def validate(values):
    errors = []
    if values.get("format") != "1":
        errors.append("format must be 1")
    expected = {"format"} | {
        "{}.{}".format(platform, field) for platform in PLATFORMS for field in FIELDS}
    for key in sorted(set(values) - expected):
        errors.append("unknown key " + key)
    for key in sorted(expected - set(values)):
        errors.append("missing key " + key)
    for platform, library in PLATFORMS.items():
        def get(field):
            return values.get("{}.{}".format(platform, field), "")

        status = get("status")
        if get("library_file") != library:
            errors.append("{}.library_file must be {}".format(platform, library))
        if status == "unresolved":
            for field in FIELDS:
                if field not in ("status", "library_file") and get(field):
                    errors.append("{0}.{1} must stay empty while {0} is unresolved".format(
                        platform, field))
        elif status == "pinned":
            for field in FIELDS:
                if not get(field):
                    errors.append("{}.{} is required for a pinned input".format(platform, field))
            for field in ("archive_sha256", "library_sha256"):
                if get(field) and not SHA256.match(get(field)):
                    errors.append("{}.{} must be a lowercase SHA-256".format(platform, field))
            url = get("archive_url")
            if url and (not url.startswith("https://") or MUTABLE_URL.search(url)):
                errors.append("{}.archive_url must be an immutable https URL".format(platform))
        else:
            errors.append("{}.status must be unresolved or pinned".format(platform))
    return errors


def main():
    default = Path(__file__).resolve().parent.parent / "packaging" / "video-runtime.lock"
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("lock", nargs="?", type=Path, default=default)
    parser.add_argument("--require-pinned", metavar="PLATFORM", choices=sorted(PLATFORMS),
                        help="fail unless this platform is pinned")
    parser.add_argument("--get", metavar="PLATFORM.FIELD", help="print one value")
    arguments = parser.parse_args()

    values, errors = parse(arguments.lock)
    errors += validate(values)
    if errors:
        for error in errors:
            print("error: " + error, file=sys.stderr)
        return 1
    if arguments.require_pinned and values[arguments.require_pinned + ".status"] != "pinned":
        print("error: the {} video runtime is not pinned yet".format(arguments.require_pinned),
              file=sys.stderr)
        return 1
    if arguments.get:
        if arguments.get not in values:
            print("error: no such key " + arguments.get, file=sys.stderr)
            return 1
        print(values[arguments.get])
        return 0
    states = ", ".join("{} {}".format(platform, values[platform + ".status"])
                       for platform in PLATFORMS)
    print("{}: valid ({})".format(arguments.lock, states))
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Read a KeyFileWriter file back with GLib and compare every value.

Usage: key_file_roundtrip_check.py FILE EXPECTATIONS.json

EXPECTATIONS is a JSON list of {"group", "key", "type", "value"} objects:
type "string" reads with get_string, "list" with get_string_list (value is
a list), and "locale" with get_locale_string for the "locale" member. GLib
must load the file with no error, as GIO does for desktop entries and Nemo
for its actions. Exits 0 with a SKIP line when PyGObject is not installed.
"""

import json
import sys


def main() -> int:
    path, expectations_path = sys.argv[1:3]
    try:
        import gi  # noqa: F401
        from gi.repository import GLib
    except ImportError:
        print("SKIP: PyGObject (GLib) is not installed")
        return 0
    with open(expectations_path, encoding="utf-8") as stream:
        expectations = json.load(stream)
    key_file = GLib.KeyFile()
    try:
        # Without KEEP_TRANSLATIONS GLib drops the other languages on load.
        key_file.load_from_file(path, GLib.KeyFileFlags.KEEP_TRANSLATIONS)
    except GLib.Error as error:
        print(f"FAIL: GLib cannot load {path}: {error.message}")
        return 1
    failures = 0
    for item in expectations:
        group, key, kind, expected = item["group"], item["key"], item["type"], item["value"]
        try:
            if kind == "string":
                actual = key_file.get_string(group, key)
            elif kind == "list":
                actual = key_file.get_string_list(group, key)
            else:
                actual = key_file.get_locale_string(group, key, item["locale"])
        except GLib.Error as error:
            actual = f"<error: {error.message}>"
        label = f"[{group}] {key}" + (f"[{item['locale']}]" if kind == "locale" else "")
        if actual == expected:
            print(f"PASS: GLib reads {label} as {actual!r}")
        else:
            print(f"FAIL: GLib reads {label} as {actual!r}, expected {expected!r}")
            failures += 1
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())

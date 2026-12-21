#!/usr/bin/env python3
"""Check a generated key file's Exec the way GLib-based launchers read it.

Usage: key_file_exec_check.py FILE GROUP PROGRAM SELECTED

Loads FILE with GLib.KeyFile (as GIO for Desktop Entries and Nemo for
.nemo_action files do), expands %F to SELECTED and %% to %, splits the result
with g_shell_parse_argv, and requires the arguments PROGRAM -- SELECTED.
Exits 0 with a SKIP line when PyGObject is not installed.
"""

import sys


def expand(command: str, selected: str, quote) -> str:
    result = []
    index = 0
    while index < len(command):
        character = command[index]
        if character == "%" and index + 1 < len(command):
            code = command[index + 1]
            if code == "%":
                result.append("%")
            elif code == "F":
                result.append(quote(selected))
            else:
                raise ValueError(f"unexpected field code %{code}")
            index += 2
            continue
        result.append(character)
        index += 1
    return "".join(result)


def main() -> int:
    path, group, program, selected = sys.argv[1:5]
    try:
        import gi  # noqa: F401
        from gi.repository import GLib
    except ImportError:
        print("SKIP: PyGObject (GLib) is not installed")
        return 0
    key_file = GLib.KeyFile()
    key_file.load_from_file(path, GLib.KeyFileFlags.NONE)
    command = key_file.get_string(group, "Exec")
    if not key_file.get_locale_string(group, "Name", None):
        print(f"FAIL: {path}: no Name in [{group}]")
        return 1
    ok, argv = GLib.shell_parse_argv(expand(command, selected, GLib.shell_quote))
    expected = [program, "--", selected]
    if not ok or argv != expected:
        print(f"FAIL: {path}: Exec {command!r} gives {argv!r}, expected {expected!r}")
        return 1
    print(f"PASS: {path}: GLib reads Exec as {argv!r}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

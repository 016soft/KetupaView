#!/usr/bin/env python3
"""Validate the supported-format catalog and generated XDG desktop entry."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("catalog", type=Path)
    parser.add_argument("desktop", type=Path)
    parser.add_argument("--installer", type=Path)
    args = parser.parse_args()

    catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
    if catalog.get("schemaVersion") != 1:
        raise ValueError("unsupported file-type catalog schema")
    mime_types = catalog["fileHandlerMimeTypes"]
    if len(mime_types) != len(set(mime_types)):
        raise ValueError("duplicate file-handler MIME type")
    forbidden = {
        "application/zip", "application/x-7z-compressed", "application/vnd.rar",
        "inode/directory",
    }
    if forbidden.intersection(mime_types):
        raise ValueError("ZIP, 7z, RAR, and directories must not be general associations")
    handler_extensions = catalog["fileHandlerExtensions"]
    if len(handler_extensions) != len(set(handler_extensions)):
        raise ValueError("duplicate file-handler extension")
    if {"zip", "7z", "rar"}.intersection(handler_extensions):
        raise ValueError("ZIP, 7z, and RAR must not be ordinary file-handler extensions")
    if "cbr" not in handler_extensions:
        raise ValueError("CBR must be an ordinary Open With file-handler extension")
    if not {"heic", "heif", "hif"}.issubset(handler_extensions):
        raise ValueError("HEIC/HEIF/HIF must be offered as ordinary Open With formats")
    if not {"image/heic", "image/heif"}.issubset(mime_types):
        raise ValueError("HEIC/HEIF MIME types must be in desktop associations")
    group_exts: dict[str, set[str]] = {}
    for group, data in catalog["contextGroups"].items():
        extensions = data["extensions"]
        if len(extensions) != len(set(extensions)):
            raise ValueError(f"duplicate extension in context group {group}")
        group_exts[group] = set(extensions)
    if group_exts["imagesAndCbz"].intersection(group_exts["zipAnd7z"]):
        raise ValueError("archive context groups overlap image/CBZ extensions")
    if group_exts["zipAnd7z"] != {"zip", "7z", "rar"}:
        raise ValueError("general archive context group must contain .zip, .7z, and .rar")
    if "cbr" not in group_exts["imagesAndCbz"]:
        raise ValueError("CBR must be in the image/comic context group")
    if not {"heic", "heif", "hif"}.issubset(group_exts["imagesAndCbz"]):
        raise ValueError("HEIC/HEIF/HIF must be in image context menu group")
    image_mimes = set(catalog["contextGroups"]["imagesAndCbz"]["mimeTypes"])
    archive_mimes = set(catalog["contextGroups"]["zipAnd7z"]["mimeTypes"])
    if "application/vnd.comicbook-rar" not in mime_types or \
       "application/vnd.comicbook-rar" not in image_mimes:
        raise ValueError("CBR must use application/vnd.comicbook-rar as an Open With type")
    if "application/vnd.rar" not in archive_mimes or \
       "application/vnd.rar" in image_mimes:
        raise ValueError("RAR must use application/vnd.rar in the general archive context group")
    desktop_files = [args.desktop]
    for desktop_path in desktop_files:
        desktop = desktop_path.read_text(encoding="utf-8")
        if desktop.count("[Desktop Entry]") != 1:
            raise ValueError(f"{desktop_path}: desktop entry must contain exactly one main group")
        exec_lines = [line for line in desktop.splitlines() if line.startswith("Exec=")]
        # "--" keeps a selected file whose name starts with "-" a path; the
        # generated per-user entries use the same "-- %F" form.
        if exec_lines != ["Exec=ketupaview -- %F"]:
            raise ValueError(f"{desktop_path}: launcher must forward selections with '-- %F'")
        # X11/XWayland WM_CLASS is "AppRun.ketupaview", "KetupaView".
        # Incorrect case breaks Plasma's window-to-desktop-entry icon match.
        classes = [line for line in desktop.splitlines()
                   if line.startswith("StartupWMClass=")]
        if classes != ["StartupWMClass=KetupaView"]:
            raise ValueError(
                f"{desktop_path}: StartupWMClass must be exactly KetupaView"
            )
        mime_lines = [line for line in desktop.splitlines() if line.startswith("MimeType=")]
        if len(mime_lines) != 1:
            raise ValueError(f"{desktop_path}: desktop entry must contain one MIME list")
        desktop_mimes = mime_lines[0][9:].rstrip(";").split(";")
        if desktop_mimes != mime_types:
            raise ValueError(f"{desktop_path}: MIME list does not match the canonical catalog")
        if any(mime in desktop_mimes for mime in forbidden):
            raise ValueError(f"{desktop_path}: advertises ZIP, 7z, RAR, or directories")
    if args.installer:
        installer = args.installer.read_text(encoding="utf-8")
        # The application and the installer's native running-app guard must
        # use the same named mutex; catch accidental changes at packaging time.
        mutexes = re.findall(r"(?m)^AppMutex=([^\r\n]+)$", installer)
        if len(mutexes) != 1:
            raise ValueError("Inno Setup must declare exactly one AppMutex guard")
        mutex_source = (Path(__file__).resolve().parent.parent /
                        "src/platform/installer_app_mutex.cpp").read_text(encoding="utf-8")
        mutex_literal = 'L"' + mutexes[0].replace("\\", "\\\\") + '"'
        if (mutex_literal not in mutex_source or
                "::CreateMutexW(" not in mutex_source or
                "::CloseHandle(" not in mutex_source):
            raise ValueError("Windows app mutex and Inno Setup AppMutex are not in sync")
        # The self-update handshake: the installer waits for this mutex.
        self_update = re.findall(r"(?m)^\s*SelfUpdateMutex = '([^']+)';", installer)
        if (len(self_update) != 1 or
                'L"' + self_update[0].replace("\\", "\\\\") + '"' not in mutex_source):
            raise ValueError("Windows self-update mutex and Inno Setup SelfUpdateMutex are not in sync")
        association_entries = re.findall(
            r'Subkey: "Software\\KetupaView\\Capabilities\\Installed\\FileAssociations";[^\n]*ValueName: "\.([a-z0-9]+)";[^\n]*ValueData: "KetupaView\.Image\.([a-z0-9]+)"',
            installer,
        )
        if not association_entries or any(extension != progid_suffix
                                          for extension, progid_suffix in association_entries):
            raise ValueError("Inno Setup handler extension/ProgID entries are malformed")
        installed_extensions = {extension for extension, _ in association_entries}
        if installed_extensions != set(handler_extensions):
            raise ValueError("Inno Setup associations do not match fileHandlerExtensions")
        open_with_extensions = set(re.findall(
            r'Subkey: "Software\\Classes\\\.([a-z0-9]+)\\OpenWithProgids"', installer))
        if open_with_extensions != set(handler_extensions):
            raise ValueError("Inno Setup OpenWithProgids entries do not match the handler catalog")
        extension_defaults = re.findall(
            r'Subkey: "Software\\Classes\\\.([a-z0-9]+)";', installer)
        if extension_defaults:
            raise ValueError("Inno Setup must not write extension default values")
    print("OS integration catalog, desktop metadata, and package lists are consistent.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError, json.JSONDecodeError) as error:
        print(f"OS integration metadata check failed: {error}", file=sys.stderr)
        raise SystemExit(1)

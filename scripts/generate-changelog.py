#!/usr/bin/env python3
"""Write CHANGELOG.md from the release notes in the AppStream metainfo.

The <release> entries of packaging/linux/com.ketupaview.KetupaView.metainfo.xml
are the only place release notes are written; software centres, Flathub and
the update dialog show them from there. This script turns them into
CHANGELOG.md for readers of the repository:

    python3 scripts/generate-changelog.py           # rewrite CHANGELOG.md
    python3 scripts/generate-changelog.py --check   # fail if it is out of date

scripts/new-version-tag.py runs it when it adds a release entry, and
tests/python/packaging_contract_tests.py fails when CHANGELOG.md does not
match the metainfo.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
from xml.etree import ElementTree

METAINFO = Path("packaging/linux/com.ketupaview.KetupaView.metainfo.xml")
CHANGELOG = Path("CHANGELOG.md")
HEADER = """# Changelog

Release notes for each KetupaView version, newest first. Generated from the
`<releases>` in `packaging/linux/com.ketupaview.KetupaView.metainfo.xml`:
edit the notes there, then run `python3 scripts/generate-changelog.py`.
"""
NO_NOTES = "No release notes yet."


def inline_text(element: ElementTree.Element) -> str:
    """The text of a <p> or <li>, with <em> and <code> as Markdown."""
    parts = [element.text or ""]
    for child in element:
        inner = inline_text(child)
        if child.tag == "em":
            parts.append(f"*{inner}*")
        elif child.tag == "code":
            parts.append(f"`{inner}`")
        else:
            parts.append(inner)
        parts.append(child.tail or "")
    return " ".join("".join(parts).split())


def description_markdown(description: ElementTree.Element | None) -> list[str]:
    """Markdown blocks for an AppStream <description> (p, ul, ol)."""
    if description is None:
        return []
    blocks = []
    for child in description:
        if child.tag == "p":
            blocks.append(inline_text(child))
        elif child.tag in ("ul", "ol"):
            items = [item for item in child if item.tag == "li"]
            marker = (lambda index: f"{index}.") if child.tag == "ol" else (lambda index: "-")
            blocks.append("\n".join(f"{marker(index)} {inline_text(item)}"
                                    for index, item in enumerate(items, start=1)))
    return [block for block in blocks if block]


def changelog(metainfo_text: str) -> str:
    root = ElementTree.fromstring(metainfo_text)
    releases = root.find("releases")
    sections = [HEADER]
    for release in [] if releases is None else releases.findall("release"):
        version = release.get("version")
        if not version:
            raise ValueError("a <release> has no version")
        date = release.get("date")
        title = f"## {version} ({date})" if date else f"## {version}"
        blocks = description_markdown(release.find("description")) or [NO_NOTES]
        sections.append("\n\n".join([title, *blocks]) + "\n")
    return "\n".join(sections)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="only check that CHANGELOG.md is up to date")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1],
                        help="repository root (default: this script's repository)")
    arguments = parser.parse_args()
    expected = changelog((arguments.root / METAINFO).read_text(encoding="utf-8"))
    target = arguments.root / CHANGELOG
    if arguments.check:
        current = target.read_text(encoding="utf-8") if target.exists() else ""
        if current != expected:
            print(f"{CHANGELOG} does not match the release notes in {METAINFO}; "
                  "run: python3 scripts/generate-changelog.py", file=sys.stderr)
            return 1
        print(f"{CHANGELOG} is up to date")
        return 0
    target.write_text(expected, encoding="utf-8")
    print(f"Wrote {CHANGELOG}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Check KetupaView TS catalogs for coverage, Qt placeholders, and plurals."""

from collections import Counter
from pathlib import Path
import argparse
import re
import sys
import xml.etree.ElementTree as ET


LANGUAGES = {"en": 2, "hu": 1, "ja": 1, "de": 2, "it": 2}
PLACEHOLDER = re.compile(r"%(?:L\d+|\d+|n)")


def catalog_entries(path: Path):
    root = ET.parse(path).getroot()
    entries = {}
    errors = []
    for context in root.findall("context"):
        name = context.findtext("name") or ""
        for message in context.findall("message"):
            source = message.findtext("source") or ""
            numerus = message.get("numerus") == "yes"
            key = (name, source, numerus)
            if key in entries:
                errors.append(f"{path.name}: duplicate message {name}: {source!r}")
            entries[key] = message.find("translation")
    return root, entries, errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("catalog_directory", type=Path)
    catalog_directory = parser.parse_args().catalog_directory
    loaded = {}
    errors = []

    for language in LANGUAGES:
        path = catalog_directory / f"ketupaview_{language}.ts"
        if not path.is_file():
            errors.append(f"Missing catalog: {path}")
            continue
        root, entries, catalog_errors = catalog_entries(path)
        loaded[language] = (root, entries)
        errors.extend(catalog_errors)
        if root.get("language") != language:
            errors.append(f"{path.name}: expected language={language!r}")
        if root.get("sourcelanguage") != "en":
            errors.append(f"{path.name}: expected sourcelanguage='en'")

    reference = loaded.get("hu", (None, {}))[1]
    for language, (root, entries) in loaded.items():
        if language != "en" and entries.keys() != reference.keys():
            missing = reference.keys() - entries.keys()
            extra = entries.keys() - reference.keys()
            errors.append(
                f"{language}: catalog keys differ (missing={len(missing)}, extra={len(extra)})"
            )
        if language == "en":
            if any(not key[2] for key in entries):
                errors.append("English catalog must contain plural forms only")
            expected_keys = {key for key in reference if key[2]}
            if entries.keys() != expected_keys:
                errors.append("English catalog does not contain exactly the application plural messages")

        total = len(entries)
        complete = 0
        for (context, source, numerus), translation in entries.items():
            if translation is None:
                errors.append(f"{language}:{context}: missing translation for {source!r}")
                continue
            if translation.get("type") in {"unfinished", "vanished", "obsolete"}:
                errors.append(f"{language}:{context}: unfinished/obsolete message {source!r}")
                continue
            placeholders = Counter(PLACEHOLDER.findall(source))
            if numerus:
                forms = translation.findall("numerusform")
                if len(forms) != LANGUAGES[language]:
                    errors.append(
                        f"{language}:{context}: expected {LANGUAGES[language]} plural forms "
                        f"for {source!r}, found {len(forms)}"
                    )
                for index, form in enumerate(forms):
                    text = form.text or ""
                    if not text.strip():
                        errors.append(f"{language}:{context}: empty plural form {index + 1} for {source!r}")
                    if Counter(PLACEHOLDER.findall(text)) != placeholders:
                        errors.append(f"{language}:{context}: placeholder mismatch in plural {source!r}")
                if forms and all((form.text or "").strip() for form in forms):
                    complete += 1
            else:
                text = "".join(translation.itertext())
                if not text.strip():
                    errors.append(f"{language}:{context}: empty translation for {source!r}")
                if Counter(PLACEHOLDER.findall(text)) != placeholders:
                    errors.append(f"{language}:{context}: placeholder mismatch for {source!r}")
                if text.strip():
                    complete += 1

        if language != "en":
            print(f"{language}: {complete}/{total} catalog entries complete")
        else:
            print(f"en: {complete}/{total} plural entries complete")

    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print("All source contexts, placeholders, and Qt plural forms are complete.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

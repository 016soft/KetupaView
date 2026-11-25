#!/usr/bin/env python3
"""Generate the single THIRD-PARTY-NOTICES.txt shipped in a binary package.

The notice is assembled from data the build already has, so it follows the
package instead of a hand-maintained list:

* every runtime DLL in the staged package must map to a component in
  components.json; an unknown DLL fails the build, so nothing ships without
  an attribution, and components with no shipped file are left out;
* Qt and the third-party code bundled in the shipped Qt modules (including
  Qt's FFmpeg) come from the Qt kit's SPDX SBOMs: version, SPDX licence
  expression and copyright text;
* vcpkg libraries use their upstream copyright file verbatim (vcpkg records
  no licence in its SBOMs, so the manifest gives the expression);
* KDE frameworks use the LICENSES folder of their pinned sources;
* "fixed" components (the Microsoft Visual C++ runtime) state their licence
  terms in the manifest; they have no SPDX licence text, and their version
  comes from the packager (--component-version ID=VERSION).

Each distinct licence text is written once at the end. For "A OR B" the
generator picks the most permissive offered licence (never Qt's commercial
licence, a GPL only when nothing else is offered); Qt itself uses the
project's documented choice (components.json qt.license_choice). The LGPL-3.0
implies the GPL-3.0 text, which may be referenced instead of repeated
(--existing-license).
A licence without an available text fails the build.
See packaging/third-party/README.md and the CI repository's AGENTS.md.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

RULE = "=" * 79
THIN_RULE = "-" * 79
# Licences that also require another licence's text to be supplied.
IMPLIED_TEXTS = {
    "LGPL-3.0-only": ["GPL-3.0-only"],
    "LGPL-3.0-or-later": ["GPL-3.0-only"],
}
# SPDX "-or-later" identifiers share the text of their base licence.
SAME_TEXT = {
    "GPL-2.0-or-later": "GPL-2.0-only",
    "GPL-3.0-or-later": "GPL-3.0-only",
    "LGPL-2.0-only": "LGPL-2.0-or-later",
    "LGPL-2.1-only": "LGPL-2.1-or-later",
    "LGPL-3.0-or-later": "LGPL-3.0-only",
}


class NoticeError(Exception):
    pass


# --- SPDX expressions -------------------------------------------------------

def _tokens(expression: str) -> list[str]:
    return re.findall(r"\(|\)|[^\s()]+", expression)


def _parse(tokens: list[str], position: int = 0):
    """Recursive-descent parser: OR binds weakest, then AND, then WITH."""
    def parse_or(i):
        node, i = parse_and(i)
        options = [node]
        while i < len(tokens) and tokens[i] == "OR":
            node, i = parse_and(i + 1)
            options.append(node)
        return (("OR", options) if len(options) > 1 else options[0]), i

    def parse_and(i):
        node, i = parse_with(i)
        parts = [node]
        while i < len(tokens) and tokens[i] == "AND":
            node, i = parse_with(i + 1)
            parts.append(node)
        return (("AND", parts) if len(parts) > 1 else parts[0]), i

    def parse_with(i):
        if i >= len(tokens):
            raise NoticeError("incomplete SPDX expression")
        if tokens[i] == "(":
            node, i = parse_or(i + 1)
            if i >= len(tokens) or tokens[i] != ")":
                raise NoticeError("unbalanced parentheses in SPDX expression")
            i += 1
        else:
            node, i = ("ID", tokens[i]), i + 1
        if i < len(tokens) and tokens[i] == "WITH":
            node, i = ("WITH", node, tokens[i + 1]), i + 2
        return node, i

    return parse_or(position)


def _identifiers(node) -> list[str]:
    kind = node[0]
    if kind == "ID":
        return [node[1]]
    if kind == "WITH":
        return _identifiers(node[1]) + [node[2]]
    return [ident for child in node[1] for ident in _identifiers(child)]


def _option_rank(node) -> tuple[int, int]:
    ids = _identifiers(node)
    commercial = any(i.startswith("LicenseRef-Qt-Commercial") for i in ids)
    strong_copyleft = any(i.startswith("GPL-") for i in ids)
    return (int(commercial), int(strong_copyleft))


def _choose(node):
    """Resolve every OR to the alternative KetupaView distributes under."""
    kind = node[0]
    if kind == "OR":
        options = [_choose(option) for option in node[1]]
        return min(options, key=_option_rank)  # stable: first best option wins
    if kind == "AND":
        return ("AND", [_choose(child) for child in node[1]])
    if kind == "WITH":
        return ("WITH", _choose(node[1]), node[2])
    return node


def _render(node, top=True) -> str:
    kind = node[0]
    if kind == "ID":
        return node[1]
    if kind == "WITH":
        return f"{_render(node[1], False)} WITH {node[2]}"
    joined = f" {kind} ".join(_render(child, False) for child in node[1])
    return joined if top else f"({joined})"


def chosen_licence(expression: str) -> tuple[str, list[str]]:
    """Return (rendered chosen expression, licence ids it needs texts for)."""
    if not expression or expression in ("NOASSERTION", "NONE"):
        raise NoticeError(f"no licence expression: {expression!r}")
    tokens = _tokens(expression)
    node, end = _parse(tokens)
    if end != len(tokens):
        raise NoticeError(f"cannot parse SPDX expression {expression!r}")
    node = _choose(node)
    return _render(node), _identifiers(node)


# --- Components -------------------------------------------------------------

@dataclass
class Component:
    name: str
    version: str
    licence: str            # chosen expression, as distributed
    licence_ids: list[str]
    copyright: str = ""
    source: str = ""
    note: str = ""
    notice_text: str = ""   # upstream copyright file, verbatim
    files: list[str] = field(default_factory=list)
    group: str = ""


def _clean(text: str) -> str:
    return "\n".join(line.rstrip() for line in text.strip().splitlines())


def _normalise(text: str) -> str:
    return re.sub(r"\s+", " ", text).strip().lower()


def load_sbom(path: Path) -> dict:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        raise NoticeError(f"missing Qt SBOM: {path}") from None


def qt_third_party(sboms: list[dict], excluded_targets: set[str]
                   ) -> tuple[list[Component], dict[str, str]]:
    """Third-party packages bundled in the shipped Qt modules.

    Attribution entries are named <Qt target>_Attribution_<component>; those of
    targets the package does not ship (manifest qt.exclude_targets) are left
    out, as are Bundled<component> libraries listed there.
    """
    found: dict[tuple[str, str], Component] = {}
    extracted: dict[str, str] = {}
    for sbom in sboms:
        for info in sbom.get("hasExtractedLicensingInfos", []):
            extracted[info["licenseId"]] = info.get("extractedText", "")
        for package in sbom.get("packages", []):
            name = package.get("name", "")
            target = name.split("_Attribution_", 1)[0] if "_Attribution_" in name else name
            if target in excluded_targets:
                continue
            if "_Attribution_" in name:
                display = name.split("_Attribution_", 1)[1]
            elif name.startswith("Bundled"):
                display = name[len("Bundled"):]
            elif name == "FFmpeg":
                display = "FFmpeg"
            else:
                continue
            expression = package.get("licenseConcluded") or package.get("licenseDeclared", "")
            licence, ids = chosen_licence(expression)
            version = package.get("versionInfo", "") or "unknown"
            key = (display.lower(), version)
            if key in found:
                continue
            found[key] = Component(
                name=display, version=version, licence=licence, licence_ids=ids,
                copyright=_clean(package.get("copyrightText", "")), group="qt-third-party")
    return sorted(found.values(), key=lambda c: c.name.lower()), extracted


def vcpkg_version(share: Path, port: str) -> str:
    spdx = share / port / "vcpkg.spdx.json"
    if not spdx.is_file():
        raise NoticeError(f"missing vcpkg SBOM for {port}: {spdx}")
    version = json.loads(spdx.read_text(encoding="utf-8"))["packages"][0].get("versionInfo", "")
    return version.split("#", 1)[0]  # drop vcpkg's port revision


def match_files(package_dir: Path, patterns: list[dict]) -> dict[str, list[str]]:
    """Map every shipped DLL to a component id; unknown DLLs are an error."""
    shipped: dict[str, list[str]] = {}
    unknown = []
    for path in sorted(package_dir.rglob("*")):
        if not path.is_file() or path.suffix.lower() != ".dll":
            continue
        relative = path.relative_to(package_dir).as_posix()
        for rule in patterns:
            if re.fullmatch(rule["pattern"], relative, flags=re.IGNORECASE):
                shipped.setdefault(rule["component"], []).append(relative)
                break
        else:
            unknown.append(relative)
    if unknown:
        raise NoticeError("shipped DLLs without a component in components.json: "
                          + ", ".join(unknown))
    # The same order on every platform (Windows paths compare case-insensitively).
    return {component: sorted(files, key=str.lower) for component, files in shipped.items()}


def build_components(manifest: dict, shipped: dict[str, list[str]], qt_sbom_dir: Path,
                     vcpkg_share: Path, kde_licenses: Path,
                     versions: dict[str, str] | None = None) -> tuple[list[Component], dict[str, str]]:
    versions = versions or {}
    components: list[Component] = []
    qt = manifest["qt"]
    sboms = [load_sbom(qt_sbom_dir / f"{module}-{qt['version']}.spdx.json")
             for module in qt["modules"]]
    third_party, extracted = qt_third_party(sboms, set(qt.get("exclude_targets", [])))
    for entry in manifest["components"]:
        files = shipped.get(entry["id"], [])
        if not files:
            continue  # not part of this package
        if entry["origin"] == "self":
            continue  # KetupaView's own files (LICENSE.txt covers them)
        if entry["origin"] == "qt":
            licence, ids = chosen_licence(qt["license"])
            # The project's documented choice among Qt's licences (THIRD_PARTY.md)
            # wins over the automatic one, but must be one Qt offers.
            choice = qt.get("license_choice")
            if choice:
                offered = re.split(r"\s+OR\s+", qt["license"])
                if choice not in offered:
                    raise NoticeError(f"Qt licence choice {choice!r} is not offered by {qt['license']!r}")
                licence, ids = chosen_licence(choice)
            # Licences for parts of Qt's output compiled into the application
            # (code generated by moc and rcc carries the Qt GPL Exception).
            for extra in qt.get("additional_licenses", []):
                licence += f"; {extra['license']} ({extra['applies_to']})"
                ids += [i for i in chosen_licence(extra["license"])[1] if i not in ids]
            components.append(Component(
                name="Qt", version=qt["version"], licence=licence, licence_ids=ids,
                copyright="Copyright (C) The Qt Company Ltd. and other contributors.",
                source=qt["source"], note=qt.get("note", ""), files=files, group="main"))
        elif entry["origin"] == "qt-sbom":
            match = [c for c in third_party if c.name == entry["sbom_name"]]
            if not match:
                raise NoticeError(f"{entry['sbom_name']} not found in the Qt SBOMs")
            component = match[0]
            third_party.remove(component)
            component.source = entry.get("source", "").format(version=component.version)
            component.note = entry.get("note", "")
            component.files = files
            component.group = "main"
            components.append(component)
        elif entry["origin"] == "vcpkg":
            port = entry["port"]
            notice = vcpkg_share / port / "copyright"
            if not notice.is_file():
                raise NoticeError(f"missing vcpkg copyright file for {port}: {notice}")
            licence, ids = chosen_licence(entry["license"])
            version = vcpkg_version(vcpkg_share, port)
            components.append(Component(
                name=entry["name"], version=version,
                licence=licence, licence_ids=ids,
                source=entry.get("source", "").format(version=version),
                note=entry.get("note", ""),
                notice_text=_clean(notice.read_text(encoding="utf-8", errors="replace")),
                files=files, group="main"))
        elif entry["origin"] == "kde":
            licence_dir = kde_licenses / entry["kde_dir"] / "LICENSES"
            ids = sorted(p.stem for p in licence_dir.glob("*.txt"))
            if not ids:
                raise NoticeError(f"no KDE licence texts in {licence_dir}")
            components.append(Component(
                name=entry["name"], version=entry["version"],
                licence=" AND ".join(ids) + " (per file; see the source)",
                licence_ids=ids, copyright=entry.get("copyright", ""),
                source=entry.get("source", ""), note=entry.get("note", ""),
                files=files, group="main"))
        elif entry["origin"] == "fixed":
            # Not open source: the terms are stated, not an SPDX licence text.
            version = versions.get(entry["id"])
            if not version:
                raise NoticeError(f"{entry['name']} is shipped but its version was not given "
                                  f"(--component-version {entry['id']}=VERSION)")
            components.append(Component(
                name=entry["name"], version=version, licence=entry["license"], licence_ids=[],
                copyright=entry.get("copyright", ""), source=entry.get("source", ""),
                note=entry.get("note", ""), files=files, group="main"))
        else:
            raise NoticeError(f"unknown component origin {entry['origin']!r}")
    return components + third_party, extracted


# --- Licence texts ----------------------------------------------------------

def licence_texts(components: list[Component], text_dirs: list[Path],
                  extracted: dict[str, str], existing: dict[str, str]) -> dict[str, str]:
    needed: list[str] = []
    for component in components:
        if component.notice_text:
            continue  # the upstream file carries the licence text itself
        for ident in component.licence_ids:
            for name in [ident] + IMPLIED_TEXTS.get(ident, []):
                if name not in needed:
                    needed.append(name)
    texts: dict[str, str] = {}
    missing = []
    for ident in needed:
        lookup = [ident, SAME_TEXT.get(ident, ident)]
        if ident in existing or SAME_TEXT.get(ident) in existing:
            continue
        for candidate in lookup:
            hit = next((d / f"{candidate}.txt" for d in text_dirs
                        if (d / f"{candidate}.txt").is_file()), None)
            if hit:
                texts[ident] = _clean(hit.read_text(encoding="utf-8", errors="replace"))
                break
            if extracted.get(candidate):
                texts[ident] = _clean(extracted[candidate])
                break
        else:
            missing.append(ident)
    if missing:
        raise NoticeError("no licence text available for: " + ", ".join(missing)
                          + " (add them to packaging/third-party/licenses)")
    return texts


# --- Output -----------------------------------------------------------------

def render(components: list[Component], texts: dict[str, str], existing: dict[str, str],
           product: str) -> str:
    main = [c for c in components if c.group == "main"]
    bundled = [c for c in components if c.group == "qt-third-party"]
    standard = {_normalise(text): ident for ident, text in texts.items()}
    out = [
        f"{product}: third-party software notices",
        RULE,
        "",
        f"{product} includes the third-party software listed below. Each component",
        "is distributed under its own licence; the complete licence texts follow the",
        "list. KetupaView itself is licensed under the GPL-3.0-only (see LICENSE).",
        "",
        "Libraries under the GNU GPL or LGPL are included as separate dynamic",
        "libraries, which you may replace with compatible modified versions. Their",
        "corresponding source code is available from the locations listed with each",
        "component.",
        "",
    ]
    for number, component in enumerate(main, 1):
        out += [THIN_RULE, f"{number}. {component.name} {component.version}".rstrip(),
                f"   Licence: {component.licence}"]
        if component.source:
            out.append(f"   Source: {component.source}")
        if component.note:
            out.append(f"   Note: {component.note}")
        if component.files:
            out.append("   Files: " + ", ".join(component.files))
        if component.copyright:
            out += ["", component.copyright]
        if component.notice_text:
            ident = standard.get(_normalise(component.notice_text))
            out += ["", f"(The licence text is {ident}, included below.)" if ident
                    else component.notice_text]
        out.append("")
    if bundled:
        out += [RULE, "Third-party code bundled in the shipped Qt modules (from Qt's SBOM)", RULE, ""]
        for component in bundled:
            out += [f"* {component.name} {component.version}: {component.licence}"]
            if component.copyright:
                out += ["  " + line for line in component.copyright.splitlines()]
            out.append("")
    out += [RULE, "Licence texts", RULE, ""]
    for ident in sorted(set(existing)):
        out += [THIN_RULE, f"{ident}: see the file {existing[ident]} in this package.", ""]
    # Identical texts once: byte-identical ones, and SPDX ids that share a
    # licence text (LGPL-2.1-only and LGPL-2.1-or-later, ...), however their
    # copies happen to be formatted.
    grouped: dict[str, list[str]] = {}
    for ident in sorted(texts, key=str.lower):
        canonical = SAME_TEXT.get(ident, ident)
        key = canonical if canonical in texts else _normalise(texts[ident])
        grouped.setdefault(key, []).append(ident)
    for idents in grouped.values():
        out += [THIN_RULE, ", ".join(idents), THIN_RULE, texts[idents[0]], ""]
    return "\n".join(out).rstrip() + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n", 1)[0])
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--package-dir", type=Path, required=True)
    parser.add_argument("--qt-sbom-dir", type=Path, required=True)
    parser.add_argument("--vcpkg-share", type=Path, required=True)
    parser.add_argument("--kde-licenses", type=Path, required=True)
    parser.add_argument("--license-texts", type=Path, action="append", required=True,
                        help="directory of <SPDX-ID>.txt licence texts (repeatable)")
    parser.add_argument("--existing-license", action="append", default=[], metavar="ID=FILE",
                        help="a licence whose text is already a file in the package")
    parser.add_argument("--component-version", action="append", default=[], metavar="ID=VERSION",
                        help="version of a shipped 'fixed' component (repeatable)")
    parser.add_argument("--product", default="KetupaView")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.output.exists():
            raise NoticeError(f"refusing to overwrite {args.output}")
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        existing = dict(item.split("=", 1) for item in args.existing_license)
        shipped = match_files(args.package_dir, manifest["windows_files"])
        versions = dict(item.split("=", 1) for item in args.component_version)
        components, extracted = build_components(
            manifest, shipped, args.qt_sbom_dir, args.vcpkg_share, args.kde_licenses, versions)
        text_dirs = list(args.license_texts) + sorted(
            p for p in args.kde_licenses.glob("*/LICENSES") if p.is_dir())
        texts = licence_texts(components, text_dirs, extracted, existing)
        args.output.write_text(render(components, texts, existing, args.product),
                               encoding="utf-8", newline="\r\n")
    except NoticeError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    main_count = sum(1 for c in components if c.group == "main")
    print(f"Wrote {args.output}: {main_count} components, "
          f"{len(components) - main_count} bundled Qt third-party entries, "
          f"{len(texts)} licence texts")
    return 0


if __name__ == "__main__":
    sys.exit(main())

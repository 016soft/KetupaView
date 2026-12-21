#!/usr/bin/env python3
"""Create the next KetupaView version tag and the matching CMake version.

Run from anywhere inside the repository:

    python scripts/new-version-tag.py            # suggest the next patch version
    python scripts/new-version-tag.py --minor    # suggest the next minor version
    python scripts/new-version-tag.py --version 1.2.0
    python scripts/new-version-tag.py --dry-run  # show what would happen

The script fetches the tags from the remote, finds the latest vMAJOR.MINOR.PATCH
tag, suggests the next version and asks for confirmation. Once accepted it sets
`project(KetupaView VERSION ...)` in CMakeLists.txt, commits that change (unless
the version is already set), and creates an annotated tag on the commit. It then
asks before pushing the commit and the tag. The same commit adds the version's
<release> entry to the AppStream metainfo when it has none yet, and the
regenerated CHANGELOG.md; write the release notes in that entry before or
after tagging (then run scripts/generate-changelog.py again). It never moves, replaces or deletes
an existing tag.

Version rules follow docs/developer/releasing.md: stable MAJOR.MINOR.PATCH, no
leading zeros, each part at most 65535 (the Windows version resource limit),
and tags are the version with a "v" prefix.
"""

from __future__ import annotations

import argparse
import datetime
import re
import subprocess
import sys
from pathlib import Path

MAX_COMPONENT = 65535
VERSION_PATTERN = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
TAG_PATTERN = re.compile(r"^v((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*))$")
PROJECT_PATTERN = re.compile(
    r"^(project\(KetupaView VERSION )([0-9]+\.[0-9]+\.[0-9]+)( LANGUAGES CXX\))$", re.MULTILINE
)
RELEASE_BRANCH = "main"
METAINFO = Path("packaging/linux/com.ketupaview.KetupaView.metainfo.xml")
RELEASES_PATTERN = re.compile(r"^([ \t]*)<releases>\n", re.MULTILINE)

Version = tuple[int, int, int]


class ScriptError(Exception):
    pass


def git(*arguments: str, check: bool = True) -> str:
    result = subprocess.run(["git", *arguments], capture_output=True, text=True)
    if check and result.returncode != 0:
        raise ScriptError(f"git {' '.join(arguments)} failed:\n{result.stderr.strip()}")
    return result.stdout.strip()


def parse_version(text: str) -> Version:
    match = VERSION_PATTERN.match(text.strip())
    if not match:
        raise ScriptError(
            f"'{text}' is not a MAJOR.MINOR.PATCH version without leading zeros")
    version = tuple(int(part) for part in match.groups())
    if any(part > MAX_COMPONENT for part in version):
        raise ScriptError(f"each version part must be at most {MAX_COMPONENT}: {text}")
    return version  # type: ignore[return-value]


def format_version(version: Version) -> str:
    return ".".join(str(part) for part in version)


def bump(version: Version, part: str) -> Version:
    major, minor, patch = version
    if part == "major":
        return (major + 1, 0, 0)
    if part == "minor":
        return (major, minor + 1, 0)
    return (major, minor, patch + 1)


def ask(question: str, default: bool = False) -> bool:
    suffix = " [Y/n] " if default else " [y/N] "
    answer = input(question + suffix).strip().lower()
    return default if not answer else answer in ("y", "yes")


def version_tags() -> dict[Version, str]:
    tags = {}
    for name in git("tag", "--list", "v*").splitlines():
        match = TAG_PATTERN.match(name.strip())
        if match:
            tags[parse_version(match.group(1))] = name.strip()
    return tags


def read_cmake_version(cmake_file: Path) -> tuple[str, Version]:
    text = cmake_file.read_text(encoding="utf-8")
    matches = PROJECT_PATTERN.findall(text)
    if len(matches) != 1:
        raise ScriptError(
            f"expected exactly one 'project(KetupaView VERSION x.y.z LANGUAGES CXX)' line "
            f"in {cmake_file}, found {len(matches)}")
    return text, parse_version(matches[0][1])


def changelog_generator():
    """scripts/generate-changelog.py, loaded as a module."""
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "generate_changelog", Path(__file__).resolve().parent / "generate-changelog.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def add_release_entry(metainfo_text: str, version_text: str, date: str) -> str | None:
    """Return the metainfo with a <release> for the version first in
    <releases>, or None when the version already has one."""
    if f'<release version="{version_text}"' in metainfo_text:
        return None
    match = RELEASES_PATTERN.search(metainfo_text)
    if not match:
        raise ScriptError(f"no <releases> element in {METAINFO}")
    entry = f'{match.group(1)}  <release version="{version_text}" date="{date}"/>\n'
    return metainfo_text[:match.end()] + entry + metainfo_text[match.end():]


def choose_version(suggested: Version, latest: Version | None, existing: set[Version]) -> Version:
    """Interactive choice; returns a validated new version."""
    while True:
        print(f"\nSuggested new version: v{format_version(suggested)}")
        answer = input("Enter to accept, or type major / minor / patch / X.Y.Z, q to quit: ")
        answer = answer.strip().lower()
        if answer in ("q", "quit"):
            raise ScriptError("cancelled; nothing was changed")
        try:
            if not answer:
                candidate = suggested
            elif answer in ("major", "minor", "patch"):
                candidate = bump(latest or (0, 0, 0), answer)
            else:
                candidate = parse_version(answer.removeprefix("v"))
            validate_new_version(candidate, latest, existing)
            return candidate
        except ScriptError as error:
            print(f"  {error}")


def validate_new_version(version: Version, latest: Version | None, existing: set[Version]) -> None:
    if version in existing:
        raise ScriptError(f"tag v{format_version(version)} already exists")
    if latest is not None and version <= latest:
        raise ScriptError(
            f"v{format_version(version)} is not newer than the latest tag v{format_version(latest)}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    bump_group = parser.add_mutually_exclusive_group()
    bump_group.add_argument("--major", action="store_true", help="suggest the next major version")
    bump_group.add_argument("--minor", action="store_true", help="suggest the next minor version")
    bump_group.add_argument("--patch", action="store_true", help="suggest the next patch version (default)")
    bump_group.add_argument("--version", help="use this exact version (X.Y.Z)")
    parser.add_argument("--remote", default="origin", help="remote to fetch tags from and push to")
    parser.add_argument("--no-fetch", action="store_true", help="do not fetch tags first")
    parser.add_argument("--dry-run", action="store_true", help="show the plan without changing anything")
    parser.add_argument("--yes", action="store_true",
                        help="accept the suggested or given version without asking "
                             "(pushing is still asked)")
    arguments = parser.parse_args()

    root = Path(git("rev-parse", "--show-toplevel"))
    cmake_file = root / "CMakeLists.txt"

    # Only committed sources may be versioned: the tag must describe exactly
    # what is built. Untracked files are allowed; they are not part of a commit.
    if git("status", "--porcelain", "--untracked-files=no"):
        raise ScriptError("the working tree has uncommitted changes; commit or stash them first")

    branch = git("rev-parse", "--abbrev-ref", "HEAD")
    if branch == "HEAD":
        raise ScriptError("HEAD is detached; check out the branch to release from")

    if not arguments.no_fetch:
        print(f"Fetching tags from {arguments.remote}…")
        git("fetch", "--tags", arguments.remote)

    tags = version_tags()
    latest = max(tags) if tags else None
    cmake_text, cmake_version = read_cmake_version(cmake_file)
    head = git("rev-parse", "--short", "HEAD")

    print(f"Branch:          {branch} ({head})")
    print(f"Latest tag:      {tags[latest] if latest else '(none)'}")
    print(f"CMake version:   {format_version(cmake_version)}")
    if latest is not None and latest in tags:
        print(f"Commits since {tags[latest]}: {git('rev-list', '--count', f'{tags[latest]}..HEAD')}")

    if arguments.version:
        suggested = parse_version(arguments.version.removeprefix("v"))
    else:
        part = "major" if arguments.major else "minor" if arguments.minor else "patch"
        suggested = bump(latest, part) if latest else cmake_version
        # A CMake version that is already ahead of the tags was prepared on
        # purpose; offer it instead of skipping past it.
        if latest is not None and cmake_version > latest and not (arguments.major or arguments.minor):
            suggested = cmake_version
    validate_new_version(suggested, latest, set(tags))

    if arguments.yes or arguments.version:
        new_version = suggested
        print(f"\nNew version: v{format_version(new_version)}")
    else:
        new_version = choose_version(suggested, latest, set(tags))
    version_text = format_version(new_version)
    tag = f"v{version_text}"

    metainfo_file = root / METAINFO
    release_date = datetime.date.today().isoformat()
    updated_metainfo = add_release_entry(
        metainfo_file.read_text(encoding="utf-8"), version_text, release_date)
    needs_cmake = new_version != cmake_version
    needs_commit = needs_cmake or updated_metainfo is not None
    print("\nPlan:")
    if needs_cmake:
        print(f"  1. Set project(KetupaView VERSION {version_text}) in CMakeLists.txt "
              f"(was {format_version(cmake_version)})")
    else:
        print(f"  1. CMakeLists.txt already has version {version_text}")
    if updated_metainfo is not None:
        print(f"     Add <release version=\"{version_text}\" date=\"{release_date}\"/> "
              f"to {METAINFO} and regenerate CHANGELOG.md")
    else:
        print(f"     {METAINFO} already has a release entry for {version_text}")
    if needs_commit:
        print(f"     and commit it on {branch}")
    else:
        print("     no commit needed")
    print(f"  2. Create the annotated tag {tag} on that commit")
    print(f"  3. Ask before pushing {branch} and {tag} to {arguments.remote}")
    if branch != RELEASE_BRANCH:
        print(f"\nNote: you are on '{branch}', not '{RELEASE_BRANCH}'. Release tags normally "
              f"point at {RELEASE_BRANCH}.")
    if arguments.dry_run:
        print("\nDry run: nothing was changed.")
        return 0
    if not ask("\nApply this plan?"):
        raise ScriptError("cancelled; nothing was changed")

    if needs_commit:
        if needs_cmake:
            updated = PROJECT_PATTERN.sub(
                lambda match: f"{match.group(1)}{version_text}{match.group(3)}", cmake_text, count=1)
            cmake_file.write_text(updated, encoding="utf-8")
            git("add", "--", str(cmake_file))
        if updated_metainfo is not None:
            metainfo_file.write_text(updated_metainfo, encoding="utf-8")
            changelog_file = root / "CHANGELOG.md"
            changelog_file.write_text(changelog_generator().changelog(updated_metainfo),
                                      encoding="utf-8")
            git("add", "--", str(metainfo_file), str(changelog_file))
        git("commit", "-m", f"Set version to {version_text}")
        print(f"Committed version {version_text} ({git('rev-parse', '--short', 'HEAD')}).")
    git("tag", "-a", tag, "-m", f"KetupaView {version_text}")
    print(f"Created tag {tag} on {git('rev-parse', '--short', 'HEAD')}.")

    if ask(f"Push {branch} and {tag} to {arguments.remote}?"):
        if needs_commit:
            git("push", arguments.remote, f"HEAD:refs/heads/{branch}")
        git("push", arguments.remote, f"refs/tags/{tag}")
        print(f"Pushed {tag} to {arguments.remote}.")
    else:
        print("Not pushed. When ready:")
        if needs_commit:
            print(f"  git push {arguments.remote} HEAD:refs/heads/{branch}")
        print(f"  git push {arguments.remote} refs/tags/{tag}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ScriptError as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)
    except (KeyboardInterrupt, EOFError):
        print("\ncancelled", file=sys.stderr)
        sys.exit(1)

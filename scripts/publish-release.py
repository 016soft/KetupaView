#!/usr/bin/env python3
"""Create a draft KetupaView release from one KetupaView-CI build.

The "Build KetupaView" action in KetupaView-CI publishes every package of a
run into one private prerelease, `ci-run-<run id>-attempt-<n>`. This script
reads that prerelease, checks that its packages are one consistent build of a
tagged version, and creates a **draft** release in the application repository
with the versioned file names the website expects:

    python scripts/publish-release.py --ci-run 43524041890
    python scripts/publish-release.py --ci-run 43524041890 --dry-run
    python scripts/publish-release.py --ci-run 43524041890 --without linux-flatpak

It needs the GitHub CLI (`gh`), logged in with access to both repositories.
It never creates, moves or deletes a tag, never publishes the draft, and
never changes a published release. Review the draft on GitHub and choose
"Publish release" there. See docs/developer/releasing.md.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

APP_REPO = "016soft/KetupaView"
CI_REPO = "016soft/KetupaView-CI"
VERSION_PATTERN = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
SHA256_PATTERN = re.compile(r"^[0-9a-f]{64}$")
COMMIT_PATTERN = re.compile(r"^[0-9a-f]{40}$")
CHECKSUMS_NAME = "SHA256SUMS.txt"
# The website shows the release notes above this marker and drops what follows.
BUILD_INFO_MARKER = "<!-- build-info -->"


@dataclass(frozen=True)
class Package:
    """One package of a CI prerelease and the name it gets in the release."""

    key: str
    label: str
    ci_name: str
    manifest: str
    checksums: str
    kind: str
    release_name: str  # "{version}" is replaced


# ASSET_NAMES: the website's scripts/sync-releases.mjs recognises exactly these
# release file names (its KINDS table), and the application's updater
# downloads the installer and AppImages by them (src/update/update_release.cpp
# releaseAssetName, scripts/serve-update-feed.py). Change them together.
PACKAGES = (
    Package("windows-installer", "Windows installer", "KetupaView-Setup.exe",
            "Windows-Installer-release-manifest.json", "Windows-Installer-SHA256SUMS.txt",
            "windows-installer", "KetupaView-{version}-Windows-x64-Setup.exe"),
    Package("windows-portable", "Windows portable ZIP", "KetupaView-Windows-x64-Portable.zip",
            "Windows-Portable-release-manifest.json", "Windows-Portable-SHA256SUMS.txt",
            "windows-portable", "KetupaView-{version}-Windows-x64-Portable.zip"),
    Package("linux-appimage", "Linux AppImage (glibc 2.39+)", "KetupaView-x86_64.AppImage",
            "Linux-release-manifest.json", "Linux-SHA256SUMS",
            "linux-appimage", "KetupaView-{version}-Linux-x86_64.AppImage"),
    Package("linux-appimage-legacy", "Linux AppImage, Legacy (glibc 2.27+)",
            "KetupaView-x86_64-Legacy.AppImage",
            "Linux-Legacy-release-manifest.json", "Linux-Legacy-SHA256SUMS",
            "linux-appimage", "KetupaView-{version}-Linux-x86_64-Legacy.AppImage"),
    Package("linux-flatpak", "Linux Flatpak bundle", "KetupaView-x86_64.flatpak",
            "Linux-Flatpak-release-manifest.json", "Linux-Flatpak-SHA256SUMS",
            "linux-flatpak", "KetupaView-{version}-Linux-x86_64.flatpak"),
)
PACKAGE_KEYS = tuple(package.key for package in PACKAGES)


class PublishError(Exception):
    """A check failed; nothing further is done."""


def ci_tag(run_id: str, attempt: int) -> str:
    if not re.fullmatch(r"[1-9][0-9]*", run_id):
        raise PublishError(f"'{run_id}' is not a CI run ID (the number at the end of the run's URL).")
    if attempt < 1:
        raise PublishError("The run attempt must be 1 or higher.")
    return f"ci-run-{run_id}-attempt-{attempt}"


def select_packages(without: list[str]) -> tuple[Package, ...]:
    unknown = sorted(set(without) - set(PACKAGE_KEYS))
    if unknown:
        raise PublishError(f"Unknown package for --without: {', '.join(unknown)}. Known: {', '.join(PACKAGE_KEYS)}.")
    selected = tuple(package for package in PACKAGES if package.key not in without)
    if not selected:
        raise PublishError("Every package was excluded; there is nothing to release.")
    return selected


def parse_checksums(text: str) -> dict[str, str]:
    """`sha256sum` output -> {file name: hash}. Accepts a UTF-8 BOM and '*name'."""
    result = {}
    for line in text.lstrip("﻿").splitlines():
        if not line.strip():
            continue
        digest, _, name = line.strip().partition(" ")
        result[name.strip().lstrip("*")] = digest.lower()
    return result


def check_manifest(package: Package, manifest: dict, checksums: dict[str, str], run_id: str, attempt: int) -> None:
    """Checks one package's own records. Raises PublishError naming the first problem."""

    def fail(message: str) -> None:
        raise PublishError(f"{package.label}: {message} ({package.manifest})")

    if manifest.get("schema_version") != 1:
        fail(f"unsupported manifest schema {manifest.get('schema_version')!r}")
    if manifest.get("application") != "KetupaView":
        fail("the manifest is not for KetupaView")
    if manifest.get("package_kind") != package.kind:
        fail(f"package kind is {manifest.get('package_kind')!r}, expected {package.kind!r}")
    if not VERSION_PATTERN.fullmatch(str(manifest.get("version", ""))):
        fail(f"version {manifest.get('version')!r} is not MAJOR.MINOR.PATCH")
    if not COMMIT_PATTERN.fullmatch(str(manifest.get("source_commit", ""))):
        fail("the source commit is missing or not a full SHA")
    if manifest.get("source_dirty") is not False:
        fail("the package was built from a modified checkout")
    if str(manifest.get("workflow_run_id")) != run_id or manifest.get("workflow_run_attempt") != attempt:
        fail(f"the package belongs to run {manifest.get('workflow_run_id')} attempt "
             f"{manifest.get('workflow_run_attempt')}, not to run {run_id} attempt {attempt}")
    record = manifest.get("package") or {}
    if record.get("filename") != package.ci_name:
        fail(f"the manifest describes {record.get('filename')!r}, expected {package.ci_name!r}")
    if not SHA256_PATTERN.fullmatch(str(record.get("sha256", ""))):
        fail("the package SHA-256 is missing or malformed")
    if not isinstance(record.get("size"), int) or record["size"] <= 0:
        fail("the package size is missing")
    if checksums.get(package.ci_name) != record["sha256"]:
        fail(f"{package.checksums} does not agree with the manifest's SHA-256")
    if package.key == "windows-installer":
        if manifest.get("installer_source_commit") != manifest["source_commit"]:
            fail("the installer scripts came from another commit than the application")


def check_consistency(manifests: dict[str, dict]) -> tuple[str, str]:
    """All packages must be one version from one commit. Returns (version, commit)."""
    versions = {manifest["version"] for manifest in manifests.values()}
    commits = {manifest["source_commit"] for manifest in manifests.values()}
    if len(versions) != 1 or len(commits) != 1:
        lines = [f"  {key}: version {manifest['version']}, commit {manifest['source_commit']}"
                 for key, manifest in manifests.items()]
        raise PublishError("The packages are not one build of one source revision:\n" + "\n".join(lines))
    if "windows-installer" in manifests and "windows-portable" in manifests:
        wrapped = (manifests["windows-installer"].get("portable") or {}).get("sha256")
        if wrapped != manifests["windows-portable"]["package"]["sha256"]:
            raise PublishError("The installer was not built from this run's portable ZIP.")
    return versions.pop(), commits.pop()


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_notes(version: str, commit: str, run_id: str, attempt: int, changes: str,
                files: list[tuple[Package, str]]) -> str:
    """Release body: the changelog first, build provenance below the website's cut marker."""
    rows = "\n".join(f"| `{package.release_name.format(version=version)}` | {package.label} | `{digest}` |"
                     for package, digest in files)
    return (
        f"{changes.strip()}\n\n"
        f"{BUILD_INFO_MARKER}\n"
        "## Build information\n\n"
        f"Source: [`{commit[:12]}`](https://github.com/{APP_REPO}/commit/{commit}) · "
        f"CI build: [run {run_id}](https://github.com/{CI_REPO}/actions/runs/{run_id}), attempt {attempt}\n\n"
        "| File | Package | SHA-256 |\n| --- | --- | --- |\n"
        f"{rows}\n\n"
        f"The same hashes are in `{CHECKSUMS_NAME}`. Installation instructions: https://ketupaview.com/en/download/\n"
    )


# ---------------------------------------------------------------- GitHub CLI

def gh(*arguments: str, check: bool = True) -> subprocess.CompletedProcess:
    result = subprocess.run(["gh", *arguments], text=True, capture_output=True)
    if check and result.returncode != 0:
        raise PublishError(f"gh {' '.join(arguments[:4])} ... failed:\n{result.stderr.strip()}")
    return result


def gh_json(*arguments: str):
    return json.loads(gh(*arguments).stdout)


def find_release(repo: str, tag: str) -> dict | None:
    """The release for a tag, drafts included (a draft has no /releases/tags/ entry)."""
    releases = gh_json("api", "--paginate", "--slurp", f"repos/{repo}/releases?per_page=100")
    for page in releases:
        for release in page:
            if release.get("tag_name") == tag:
                return release
    return None


def generated_changes(tag: str) -> str:
    result = gh("api", "-X", "POST", f"repos/{APP_REPO}/releases/generate-notes", "-f", f"tag_name={tag}", check=False)
    if result.returncode == 0:
        body = json.loads(result.stdout).get("body", "").strip()
        if body:
            return body
    print("  ! GitHub could not generate release notes; the draft gets a placeholder to fill in.")
    return "## What's Changed\n\n- _Write the changes of this version here._"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ci-run", required=True, metavar="RUN_ID",
                        help="successful 'Build KetupaView' run ID in KetupaView-CI")
    parser.add_argument("--attempt", type=int, default=1, help="run attempt (default 1)")
    parser.add_argument("--without", action="append", default=[], metavar="PACKAGE", choices=PACKAGE_KEYS,
                        help=f"leave a package out of the release; repeatable ({', '.join(PACKAGE_KEYS)})")
    parser.add_argument("--replace-draft", action="store_true",
                        help="delete an existing DRAFT release of the same tag first (never a published one)")
    parser.add_argument("--dry-run", action="store_true",
                        help="check the CI release and the tag, download only the small records, create nothing")
    parser.add_argument("--keep-downloads", metavar="DIR", help="download into DIR and keep it")
    arguments = parser.parse_args()

    if shutil.which("gh") is None:
        raise PublishError("The GitHub CLI 'gh' is required: https://cli.github.com/")

    run_id, attempt = arguments.ci_run, arguments.attempt
    packages = select_packages(arguments.without)
    source_tag = ci_tag(run_id, attempt)

    print(f"Reading {CI_REPO} release {source_tag} ...")
    result = gh("api", f"repos/{CI_REPO}/releases/tags/{source_tag}", check=False)
    if result.returncode != 0:
        raise PublishError(f"No CI release {source_tag} in {CI_REPO}. Check the run ID and attempt, "
                           "and that the run finished successfully.")
    assets = {asset["name"]: asset for asset in json.loads(result.stdout).get("assets", [])}
    missing = [f"{package.key} ({name})" for package in packages
               for name in (package.ci_name, package.manifest, package.checksums) if name not in assets]
    if missing:
        raise PublishError("The CI release lacks:\n  " + "\n  ".join(missing) +
                           "\nBuild with target 'all', or leave a package out on purpose with --without <package>.")

    with tempfile.TemporaryDirectory(prefix="ketupaview-release-") as temporary:
        work = Path(arguments.keep_downloads).resolve() if arguments.keep_downloads else Path(temporary)
        records, staging = work / "records", work / "release"
        for directory in (records, staging):
            directory.mkdir(parents=True, exist_ok=True)

        patterns = [flag for package in packages for name in (package.manifest, package.checksums)
                    for flag in ("-p", name)]
        gh("release", "download", source_tag, "-R", CI_REPO, "-D", str(records), "--clobber", *patterns)

        manifests = {}
        for package in packages:
            manifest = json.loads((records / package.manifest).read_text(encoding="utf-8-sig"))
            checksums = parse_checksums((records / package.checksums).read_text(encoding="utf-8-sig"))
            check_manifest(package, manifest, checksums, run_id, attempt)
            record, asset = manifest["package"], assets[package.ci_name]
            if asset["size"] != record["size"]:
                raise PublishError(f"{package.label}: the CI asset is {asset['size']} bytes, the manifest says {record['size']}.")
            digest = asset.get("digest") or ""
            if digest.startswith("sha256:") and digest[7:] != record["sha256"]:
                raise PublishError(f"{package.label}: GitHub's digest of the CI asset differs from the manifest.")
            manifests[package.key] = manifest
        version, commit = check_consistency(manifests)
        tag = f"v{version}"
        print(f"  {len(packages)} packages, version {version}, source {commit[:12]}")

        result = gh("api", f"repos/{APP_REPO}/commits/refs/tags/{tag}", "--jq", ".sha", check=False)
        if result.returncode != 0:
            raise PublishError(f"Tag {tag} does not exist in {APP_REPO}. Create and push it first "
                               "(scripts/new-version-tag.py), then build that tag in CI.")
        if result.stdout.strip() != commit:
            raise PublishError(f"Tag {tag} is commit {result.stdout.strip()[:12]}, but the packages were built from "
                               f"{commit[:12]}. Run 'Build KetupaView' with source_ref = {tag}.")
        print(f"  tag {tag} matches the built commit")

        existing = find_release(APP_REPO, tag)
        if existing and not existing.get("draft"):
            raise PublishError(f"{tag} is already published: {existing.get('html_url')}\n"
                               "A published release is never changed. Ship changes as a new version.")
        if existing and not arguments.replace_draft:
            raise PublishError(f"A draft for {tag} already exists: {existing.get('html_url')}\n"
                               "Delete it on GitHub, or rerun with --replace-draft.")

        if arguments.dry_run:
            print("\nDry run: all checks passed. The draft would contain:")
            for package in packages:
                print(f"  {package.release_name.format(version=version)}")
            print(f"  {CHECKSUMS_NAME}")
            if existing:
                print(f"The existing draft would be replaced: {existing.get('html_url')}")
            return 0

        print("Downloading the packages ...")
        files = []
        for package in packages:
            gh("release", "download", source_tag, "-R", CI_REPO, "-D", str(records), "--clobber", "-p", package.ci_name)
            expected = manifests[package.key]["package"]["sha256"]
            actual = sha256_of(records / package.ci_name)
            if actual != expected:
                raise PublishError(f"{package.label}: the downloaded file has SHA-256 {actual}, the manifest says {expected}.")
            target = staging / package.release_name.format(version=version)
            shutil.move(str(records / package.ci_name), target)
            files.append((package, actual))
            print(f"  verified {target.name}")
        (staging / CHECKSUMS_NAME).write_text(
            "".join(f"{digest}  {package.release_name.format(version=version)}\n" for package, digest in files),
            encoding="utf-8", newline="\n")

        notes = staging.parent / "release-notes.md"
        notes.write_text(build_notes(version, commit, run_id, attempt, generated_changes(tag), files),
                         encoding="utf-8", newline="\n")

        if existing:
            print(f"Deleting the existing draft for {tag} ...")
            gh("api", "-X", "DELETE", f"repos/{APP_REPO}/releases/{existing['id']}")
        print(f"Creating the draft release {tag} ...")
        uploads = [str(staging / package.release_name.format(version=version)) for package, _ in files]
        gh("release", "create", tag, "-R", APP_REPO, "--draft", "--verify-tag",
           "--title", f"KetupaView {version}", "--notes-file", str(notes),
           *uploads, str(staging / CHECKSUMS_NAME))

    created = find_release(APP_REPO, tag)
    print(f"\nDraft created: {created.get('html_url') if created else f'https://github.com/{APP_REPO}/releases'}")
    print("Next: test the downloads, edit the notes above the build-info marker, then choose 'Publish release'.")
    print("The website updates itself after publishing (docs/developer/releasing.md).")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except PublishError as error:
        print(f"publish-release: {error}", file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)

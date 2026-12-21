# Versioning and releasing

For maintainers: the version number, tags, and turning a KetupaView-CI build
into a published GitHub Release. Building packages locally is in
[packaging](../../packaging/README.md).

KetupaView uses one source version: the `VERSION` in the top-level
`project(KetupaView VERSION ... LANGUAGES CXX)` declaration. Change that one
value when preparing the next version, commit the change, and build the
resulting source revision.

## Creating the next version tag

`scripts/new-version-tag.py` does the version change and the tag together:

```sh
python scripts/new-version-tag.py            # next patch version
python scripts/new-version-tag.py --minor    # or --major, or --version X.Y.Z
python scripts/new-version-tag.py --dry-run  # only show the plan
```

`bash scripts/new-version-tag.sh` starts the same script from any directory
(including Git Bash on Windows) with the first Python 3.9+ it finds
(`PYTHON`, then `python3`, `python`, `py`) and passes every option through.

It refuses a working tree with uncommitted changes, fetches the remote's tags,
shows the latest `vX.Y.Z` tag and the CMake version, and suggests the next
version (a CMake version already ahead of the tags is offered as is). At the
prompt, Enter accepts the suggestion; `major`, `minor`, `patch` or an exact
`X.Y.Z` choose another. The version must follow the contract below and be
newer than every existing tag. After confirmation it sets the CMake version,
adds a `<release>` entry for it to the AppStream metainfo when it has none
(and regenerates `CHANGELOG.md`), commits them as `Set version to X.Y.Z` (skipped when nothing changed),
creates the annotated tag `vX.Y.Z` on that commit, and asks before pushing the
branch and the tag. It never moves or replaces an existing tag, and it warns
when the current branch is not `main`.

## AppStream release entry

Software centres show the release history from
[`packaging/linux/com.ketupaview.KetupaView.metainfo.xml`](../../packaging/linux/com.ketupaview.KetupaView.metainfo.xml).
Every version needs a `<release version="X.Y.Z" date="YYYY-MM-DD">` entry,
newest first; `ketupaview_packaging_contract_tests` fails when the CMake
version has none. `new-version-tag.py` adds an empty entry dated today. To
ship release notes in software centres, add the entry with a short
`<description>` in a commit before running the script (it keeps an existing
entry), or fill it in afterwards for the next build.

[`CHANGELOG.md`](../../CHANGELOG.md) is generated from these entries: after
editing release notes, run `python3 scripts/generate-changelog.py`.
`ketupaview_packaging_contract_tests` fails while it is out of date. The
GitHub release notes (below) are written separately for each release.

## Version contract

Versions are stable numeric `MAJOR.MINOR.PATCH`, with no leading zeroes.
Each component must be at most 65535 to fit the Windows version resource. Git
tags add a `v` prefix, so version `0.1.0` corresponds to tag `v0.1.0`.
Prerelease suffixes are not supported.

CMake generates the shared version header and `ketupaview-version.json` in
the build root. This supplies:

- the application's Qt version and **Help → About** label;
- `ketupaview --version`;
- Windows executable ProductVersion `0.1.0` and FileVersion `0.1.0.0`;
- the Inno installer version, read from the portable package metadata;
- release validation and the versioned download filenames.

The Inno `AppId`, Qt application name, and settings identity stay stable when
the version changes. They identify the application, not an individual release.

Generated metadata has this schema:

```json
{
  "schema_version": 1,
  "version": "0.1.0",
  "source_commit": "<full 40-character Git commit>",
  "source_dirty": false
}
```

The metadata refreshes during configure and every application build, including
incremental builds after a new commit. Local builds from modified checkouts
remain supported and record `source_dirty: true`. Extracted source archives
without Git metadata record an empty `source_commit`; their application version
still comes from CMake. Neither case is eligible for release publication.

The Windows portable package contains the generated JSON at its root. Native
Linux installs put it in `share/ketupaview` under the installation prefix
(using CMake's configured data directory). The AppImage contains it at
`usr/share/ketupaview/ketupaview-version.json` within its AppDir. Internal
packaging output names remain unchanged; release preparation gives the final
uploads their versioned names.

## Release pipeline

A release passes through three repositories. You run steps 1 and 3 here,
start step 2 and do step 4 on GitHub; step 5 is automatic.

1. **Tag the version here.** `scripts/new-version-tag.py` sets the CMake
   version, creates `vX.Y.Z` and pushes it.
2. **Build it in KetupaView-CI.** Actions → **Build KetupaView** → target
   `all`, `source_ref` = the tag (`vX.Y.Z`). A successful run publishes every
   package into one private prerelease in the CI repository, named
   `ci-run-<run id>-attempt-<n>`. The run ID is the number at the end of the
   run's URL.
3. **Create the draft release** from this repository:

   ```sh
   python scripts/publish-release.py --ci-run <run id> --dry-run   # checks only
   python scripts/publish-release.py --ci-run <run id>
   ```

4. **Review and publish on GitHub.** Open the draft under Releases, test the
   downloads, edit the notes, and choose **Publish release**.
5. **The website updates itself.** The website repository checks this
   repository's releases every hour, commits the new release data, and
   Cloudflare Pages redeploys <https://ketupaview.com>. To update it at once,
   run *Sync releases* by hand in the website repository. Nothing in this
   repository writes to the website repository.

### What `publish-release.py` checks and does

It needs the [GitHub CLI](https://cli.github.com/) (`gh`), logged in with
access to both repositories. Before anything is created it checks that:

- the CI prerelease has every selected package with its
  `release-manifest.json` and checksum file;
- each manifest is for this run and attempt, a clean checkout
  (`source_dirty: false`), the expected package kind and file name, and agrees
  with its checksum file and with GitHub's size and digest of the asset;
- all packages have the same version and the same source commit, and the
  installer was built from this run's portable ZIP;
- the tag `v<version>` exists here and is exactly that commit;
- no release of that tag is published, and no draft exists (or
  `--replace-draft` was given; only a draft is ever deleted).

It then downloads the packages, verifies each file's SHA-256 against its
manifest, gives the files their release names, writes `SHA256SUMS.txt`, and
creates the draft with GitHub's generated notes. It never creates or moves a
tag and never publishes.

| Option | Effect |
| --- | --- |
| `--dry-run` | Run every check that needs no package download; create nothing |
| `--attempt N` | Use attempt `N` of the CI run (default 1) |
| `--without PACKAGE` | Leave out `windows-installer`, `windows-portable`, `linux-appimage`, `linux-appimage-legacy` or `linux-flatpak`; repeatable |
| `--replace-draft` | Delete an existing draft of the same tag and create it again |
| `--keep-downloads DIR` | Keep the downloaded and renamed files in `DIR` |

Every package, including the Flatpak, is part of a release by default. The
Flatpak is built on KDE's stable 6.11 runtime from
`packaging/flatpak/com.ketupaview.KetupaView.json`; see
[Linux Flatpak](../../packaging/README.md#linux-flatpak).

### Release notes and the website

The draft's body has two parts, separated by the line `<!-- build-info -->`:

- **Above it:** the changelog. GitHub's generated "What's Changed" is the
  starting point; rewrite it for users. The website shows this part on
  <https://ketupaview.com/en/releases/>.
- **Below it:** source commit, CI run and the SHA-256 table. It stays on
  GitHub only. Keep the marker line when editing.

Editing the notes of a published release updates the website the same way.

Release downloads are served from this repository's release assets. They
work for visitors only once this repository is public.

## Assets and subsequent releases

For version `0.2.0`, a release contains:

| File | Package |
| --- | --- |
| `KetupaView-0.2.0-Windows-x64-Setup.exe` | Windows installer |
| `KetupaView-0.2.0-Windows-x64-Portable.zip` | Windows portable ZIP |
| `KetupaView-0.2.0-Linux-x86_64.AppImage` | AppImage for glibc 2.39+ (Ubuntu 24.04 and newer) |
| `KetupaView-0.2.0-Linux-x86_64-Legacy.AppImage` | AppImage for glibc 2.27+ (Ubuntu 18.04 and newer) |
| `KetupaView-0.2.0-Linux-x86_64.flatpak` | Flatpak bundle (without its runtime) |
| `SHA256SUMS.txt` | SHA-256 of the files above |

The website recognises packages by these names (`KINDS` in its
`scripts/sync-releases.mjs`); change `PACKAGES` in `publish-release.py` and
that table together. GitHub also shows its generated source-code archives.

For a subsequent release, repeat the pipeline with a new version. Published
versions and their source tags keep their meaning; ship changed code or a
corrected package under a new version.

Publishing makes the release GitHub's `latest`, and installed copies offer
it within a day ([self-update internals](self-update.md)): the Windows installer
and the AppImages download their own file by the names above and check it
against `SHA256SUMS.txt`. Releases are not code-signed.

The draft does not replace the [acceptance checklist](../../packaging/README.md#acceptance-checklist)
(including the video tests) or the corresponding-source requirements in
[`packaging/source-release/README.md`](../../packaging/source-release/README.md).
The open items before a public release are listed in the
[roadmap](roadmap.md#before-a-public-release).

## Focused validation

The regular CTest suite includes version metadata tests and About/i18n version
checks. The publish script's checks run without network access:
`python3 tests/python/publish_release_tests.py`. The metadata tests can also run
without Qt:

```bash
python3 tests/python/version_metadata_tests.py \
  --cmake cmake \
  --module cmake/KetupaViewVersion.cmake \
  --work-dir build/agents/version-check/fixtures
```

The standalone tests cover clean and dirty checkouts, Git worktrees, source
archives, incremental commit updates, and invalid versions. Native Windows
resource/installer behavior and the full Qt application still require their
normal platform builds and tests.

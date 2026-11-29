# Versioning and preparing a release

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
commits it as `Set version to X.Y.Z` (skipped when CMake already has it),
creates the annotated tag `vX.Y.Z` on that commit, and asks before pushing the
branch and the tag. It never moves or replaces an existing tag, and it warns
when the current branch is not `main`.

## Version contract

The first release workflow supports stable numeric `MAJOR.MINOR.PATCH`
versions, with no leading zeroes. Each component must be at most 65535 to fit
the Windows version resource. Git tags add a `v` prefix, so version `0.1.0`
corresponds to tag `v0.1.0`. Prerelease suffixes are not supported by this
initial workflow.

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

A release passes through three repositories. Only steps 2 and 4 are manual.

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
5. **The website updates itself.** `.github/workflows/notify-website.yml`
   starts the website repository's *Sync releases* workflow, which commits the
   new release data; Cloudflare Pages then redeploys <https://ketupaview.com>.
   The website also checks for releases every hour, so it catches up without
   this workflow.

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

The Flatpak is part of a release by default. It is built on KDE's stable
Qt 6.11 runtime (see the CI repository's `docs/flatpak-local-test.md`) and is
still a test bundle, so decide per release whether to ship it, and use
`--without linux-flatpak` if not.

### Release notes and the website

The draft's body has two parts, separated by the line `<!-- build-info -->`:

- **Above it:** the changelog. GitHub's generated "What's Changed" is the
  starting point; rewrite it for users. The website shows this part on
  <https://ketupaview.com/en/releases/>.
- **Below it:** source commit, CI run and the SHA-256 table. It stays on
  GitHub only. Keep the marker line when editing.

Editing the notes of a published release updates the website the same way.

### One-time setup for the website notification

- Enable GitHub Actions for this repository (allowing
  `notify-website.yml` is enough).
- Add the Actions secret `WEBSITE_DISPATCH_TOKEN`: a fine-grained personal
  access token limited to `016soft/KetupaView-Web` with **Contents: read and
  write**.
- A release event runs the workflow file from the released tag's commit, so
  the workflow must be part of the tagged revision.

Without this setup the website still updates at its next hourly check, or
when *Sync releases* is started by hand in the website repository.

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

The CI repository's older **Prepare KetupaView release** workflow (three
separate run IDs, three assets) predates the single build workflow and does
not accept its prereleases. Use `publish-release.py` instead.

Publishing makes the release GitHub's `latest`, and installed copies offer
it within a day ([automatic updates](auto-update.md)): the Windows installer
and the AppImages download their own file by the names above and check it
against `SHA256SUMS.txt`. Releases are not code-signed.
Before public distribution, retain the existing packaging acceptance and
corresponding-source requirements in [`packaging/README.md`](../packaging/README.md)
and [`packaging/source-release/README.md`](../packaging/source-release/README.md).
The draft workflow does not certify or replace those checks.

## Video playback in a release

- **Windows:** the release build links Qt Multimedia; `windeployqt` deploys
  its `multimedia` plugins and the LGPL FFmpeg DLLs Qt ships, and the
  packager verifies they are present after pruning (`-RequireVideo` refuses
  a build without video).
- **Linux:** the AppImage must bundle Qt Multimedia's FFmpeg plugin and the
  FFmpeg libraries it links; the packager refuses FFmpeg resolved from the
  host. The Ubuntu 18.04 build environment does not provide them yet.
- Verify decoding of the video fixtures and real playback in a desktop
  session on each platform.
- Before publishing, review the Qt Multimedia and FFmpeg licensing, notices
  and corresponding source of the exact shipped binaries.
  Experimental archives are **not** automatically approved for release.

## Focused validation

The regular CTest suite includes version metadata tests and About/i18n version
checks. The publish script's checks run without network access:
`python3 tests/publish_release_tests.py`. The metadata tests can also run
without Qt:

```bash
python3 tests/version_metadata_tests.py \
  --cmake cmake \
  --module cmake/KetupaViewVersion.cmake \
  --work-dir build/agents/version-check/fixtures
```

The standalone tests cover clean and dirty checkouts, Git worktrees, source
archives, incremental commit updates, and invalid versions. Native Windows
resource/installer behavior and the full Qt application still require their
normal platform builds and tests.

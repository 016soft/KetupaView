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

## Prepare the first draft

1. Merge the versioning changes in KetupaView and the release workflow changes
   in KetupaView-CI. Configure the CI repository's `KETUPAVIEW_RELEASE_TOKEN`
   secret with permission to create releases and upload assets in
   `016soft/KetupaView`. See the CI repository's
   [release publishing runbook](https://github.com/016soft/KetupaView-CI/blob/main/docs/release-publishing.md)
   for the exact token setup and workflow details.
2. Choose a committed application revision whose CMake version is the desired
   release version. Create the matching source tag in **KetupaView**, for
   example `v0.1.0`. The publisher requires an existing tag and does not create
   or move it. All three packages must use the commit to which that tag resolves.
3. Run a new Windows portable build and the **Ubuntu 18.04** Linux AppImage
   build from that exact tag or commit. Build the Inno installer from that
   portable ZIP, using the same application source revision. Keep the three
   successful workflow run IDs.
4. In KetupaView-CI, open Actions → **Prepare KetupaView release** → Run
   workflow. Supply the following inputs:

   | Input | Value |
   | --- | --- |
   | `tag` | Existing application tag, for example `v0.1.0` |
   | `portable_run_id` | Successful Windows portable workflow run ID |
   | `installer_run_id` | Successful Inno installer workflow run ID |
   | `appimage_run_id` | Successful Ubuntu 18.04 AppImage workflow run ID |

5. Inspect the resulting draft under KetupaView's Releases. Download and test
   the packages, check the About version, and review the release notes. The
   action always leaves a **draft**; publishing is a separate manual step.

The publisher checks the selected runs, source commit, version, package
manifests, and asset hashes. It does not select whichever build happens to be
latest. Older successful runs without release metadata must be rebuilt; adding
a new filename or Git tag cannot change the version embedded in an existing
binary. Installer previews using an older metadata-free portable ZIP also need
a new portable build before they can use the current installer builder.

## Assets and subsequent releases

For version `0.1.0`, the three application downloads are:

- `KetupaView-0.1.0-Windows-x64-Portable.zip`
- `KetupaView-0.1.0-Windows-x64-Setup.exe`
- `KetupaView-0.1.0-Linux-x86_64.AppImage`

The `.AppImage` is uploaded directly; the Actions artifact ZIP is only a
transport container. GitHub may also display its automatically generated
source-code archives. Release and asset visibility follows repository
visibility; a release in a private repository remains private.

For a subsequent release, update the source version once, create the matching
tag on the intended commit, and repeat the builds and draft preparation.
Published versions and their source tags should retain their original meaning;
ship changed code or a corrected package under a new version.

Draft preparation does not implement in-app update checking or code signing.
Before public distribution, retain the existing packaging acceptance and
corresponding-source requirements in [`packaging/README.md`](../packaging/README.md)
and [`packaging/source-release/README.md`](../packaging/source-release/README.md).
The draft workflow does not certify or replace those checks.

## Video playback in a release

Current releases are image-only. Once KetupaView-CI provides the pinned
libmpv input, a release states its video status explicitly:

- The source revision's `packaging/video-runtime.lock` must have the
  platform `pinned` (`python3 scripts/check-video-runtime-lock.py
  --require-pinned windows-x64`, likewise `linux-x86_64`). Packages built with
  `-AllowUnpinnedVideoRuntime` / `--allow-unpinned-video-runtime` are local
  tests and are never release assets.
- Both builds configure with `-DKETUPAVIEW_ENABLE_MPV=ON
  -DKETUPAVIEW_REQUIRE_MPV=ON` (an image-only release uses
  `-DKETUPAVIEW_ENABLE_MPV=OFF`), and the packaged
  `--video-library-check --require-bundled-mpv` must have passed.
- The draft notes say whether video playback is included, with the mpv and
  FFmpeg versions and build identity from the lock file (also in the Windows
  `licenses/BUILD-INFO.txt` and the AppImage's
  `usr/share/doc/ketupaview/VIDEO-RUNTIME.txt`).
- The corresponding source of libmpv, FFmpeg and every codec library inside
  the shipped binaries is part of the source-release bundle, and the codec
  patent review is complete; see
  [`packaging/source-release/README.md`](../packaging/source-release/README.md).

## Focused validation

The regular CTest suite includes version metadata tests and About/i18n version
checks. The metadata tests can also run without Qt:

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

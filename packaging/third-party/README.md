# Third-party notices for binary packages

Binary packages ship KetupaView's own `LICENSE.txt` and `NOTICE.txt` and **one**
generated `THIRD-PARTY-NOTICES.txt`: every bundled third-party component with
its version, SPDX licence, copyright and source location, followed by each
licence text once. There is no per-component `licenses/` folder.

`generate-notices.py` builds the file from data the build already has:

| Data | Used for |
|---|---|
| The staged package's DLLs | which components are shipped: every DLL must match a `windows_files` pattern in `components.json`, otherwise packaging fails |
| Qt kit SBOMs (`<Qt>/sbom/<module>-<version>.spdx.json`) | Qt, FFmpeg (shipped with Qt Multimedia) and the third-party code bundled in the shipped Qt modules |
| vcpkg `share/<port>/copyright` and `vcpkg.spdx.json` | upstream notice text (verbatim) and version; the licence expression comes from `components.json`, because vcpkg records none |
| `<build>/kimageformats-licenses/<project>/LICENSES` | KArchive and KImageFormats licence texts |
| `licenses/<SPDX-ID>.txt` | other licence texts, from [SPDX license-list-data](https://github.com/spdx/license-list-data) v3.29.0 (`text/<ID>.txt`) |

For `A OR B` expressions the generator records the most permissive offered
licence: never Qt's commercial licence, and a GPL only when no other option
exists. Qt itself uses the project's documented choice, `qt.license_choice`
(GPL-3.0-only, as recorded in `THIRD_PARTY.md`); it must be one of Qt's
offered licences. The GPL-3.0 text (also required by the LGPL-3.0) is
KetupaView's own `LICENSE.txt` and is referenced rather than repeated.

## When packaging fails

- **`shipped DLLs without a component`**: a new DLL reached the package. Add a
  `windows_files` pattern for it, and a component (with licence and source) if
  it belongs to a new library. Do not add a catch-all pattern.
- **`no licence text available for: <IDs>`**: a component uses a licence with
  no text yet. Add `licenses/<ID>.txt` from SPDX license-list-data (same tag),
  or a `LicenseRef-*` text the SBOM does not carry.
- **`<name> not found in the Qt SBOMs`**: the Qt kit changed; check the SBOM
  package names.

When Qt bundles code for a target KetupaView does not ship, add the target to
`qt.exclude_targets` so the notice lists only shipped code.

Run the tests with:

```sh
python3 tests/python/third_party_notices_tests.py packaging/third-party/generate-notices.py
```

The policy behind this (what must be shipped, LGPL source pointers, what never
to bundle) is in `AGENTS.md` of the KetupaView-CI repository.

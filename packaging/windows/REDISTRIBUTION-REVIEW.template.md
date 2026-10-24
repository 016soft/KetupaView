# Windows binary redistribution review

Complete this review using the exact files, versions, and applicable Microsoft,
Qt, and upstream terms from the binary being packaged. Do not approve a row
based only on a valid digital signature or the fact that a DLL is installed.
Attach/link exact upstream notices and document the version/source used.

After verifying every staged binary and completing all table rows, add a
`REVIEW-STATUS: APPROVED` line and one exact hash record per sensitive file in
this format: `APPROVED-FILE: dxcompiler.dll SHA256=<64 lowercase hex digits>`.
The packaging script compares each record to the staged file hash.

REVIEW-STATUS: NOT APPROVED

| File | Version / SHA-256 | Origin verified | Redistribution permission verified | Notice/source captured | Reviewer notes |
|---|---|---|---|---|---|
| `d3dcompiler_47.dll` | | NO | NO | NO | |
| `dxcompiler.dll` | | NO | NO | NO | |
| `dxil.dll` | | NO | NO | NO | |
| `opengl32sw.dll` (if shipped) | | NO | NO | NO | |
| Qt modules/plugins and SBOMs | | NO | NO | NO | |
| Other Windows runtime files | | NO | NO | NO | |

Also record whether the reviewer is authorized to redistribute each Microsoft
component under the applicable Visual Studio/Windows SDK terms. The package
script refuses to create a Windows package unless every file actually staged
has an approved row and this review says `REVIEW-STATUS: APPROVED`.

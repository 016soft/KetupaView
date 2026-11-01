# Archive password support

KetupaView supports password-protected image members in ZIP and CBZ through its
existing libzip reader. No new archive library, external process, or persistent
credential store is required. The implementation preserves indexed ZIP member
identity checks, decompressed-size limits, and normal asynchronous loading.

## What happens when an archive needs a password

Encrypted ZIP/CBZ image members remain visible in the archive page listing.
When an image requires decryption, KetupaView first tries passwords previously
confirmed valid during the current application process, if the user allowed
automatic reuse. If none unlocks the member, KetupaView displays a password
dialog. The dialog includes:

- **Password**: initially hidden, with **Show password** unchecked.
- **Remember password until the application closes**: checked by default.
- **Try this password for following archives**: checked by default, and disabled
  if remembering is turned off.

A submitted password becomes *valid* only after the encrypted image member is
read completely and libzip's size/integrity checks succeed. A wrong password
is not added to the remembered list. Successful passwords are tried in order
for later encrypted ZIP/CBZ members before prompting; multiple different
passwords can be remembered. A password entered without automatic reuse works
only for the archive where it was entered.

Unchecking **Remember** retains the submitted password only while viewing
that archive, so page navigation still works; it is dropped when a different
image collection is displayed. No passwords or password settings are written
to QSettings, logs, files, or OS credential stores. All remembered passwords
disappear when the KetupaView process exits.

## Scope and limitations

- Traditional PKWARE encrypted ZIP and ZIP AES methods supported by the
  packaged libzip (including AES-256 where available) can be read.
- This does not enable ZIP encrypted central directories, unsupported encryption
  methods or unsupported encrypted compression combinations.
- RAR/CBR and 7z encryption remain unsupported. RAR5 keeps its existing
  conservative encrypted-metadata rejection; no proprietary decoder, RAR
  rewrite, or external archive process is introduced.
- Only image members are opened, not arbitrary archived files. A ZIP/CBZ
  read without a central-directory locator still uses the legacy libarchive
  path, where encrypted members are not supported. Normal viewer navigation
  uses the indexed libzip path.
- Some corrupt encrypted archives can resemble a wrong password to libzip.
  The user can cancel the prompt; the app never treats a failed read as a
  verified password.

## Verification

The focused `ketupaview_archive_tests` includes generated encrypted ZIP/CBZ
fixtures for missing/incorrect/correct passwords, multiple remembered passwords,
automatic reuse, opt-outs, session clearing, the dialog defaults and show
toggle, and AES-256 when supported by both directions of libzip.

Run the archive-focused tests on a configured Windows or Linux build:

```sh
ctest --test-dir <build-directory> -R '^ketupaview_archive_tests$' --output-on-failure
```

Manually check File → Open, drag-and-drop, subsequent archive navigation,
repeated incorrect entries, Cancel, and keyboard focus on native Windows and
Linux desktops. The existing KetupaView-CI workflow dispatches accept a
`source_ref`, so feature branch builds do not require a CI code change.
For Linux release verification use only the Ubuntu **18.04** AppImage workflow.

## Future RAR/7z password support

A brief evaluation plan for using bit7z and the full 7-Zip engine to support
RAR/CBR and 7z passwords, potentially replacing libarchive after compatibility,
licensing, and Ubuntu 18.04 packaging checks, is in
[bit7z archive backend evaluation](bit7z-archive-backend-evaluation.md).

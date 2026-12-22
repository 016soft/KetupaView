# Screenshots

The AppStream metainfo
([`packaging/linux/com.ketupaview.KetupaView.metainfo.xml`](../../packaging/linux/com.ketupaview.KetupaView.metainfo.xml))
links these images from the `main` branch, so software centres and Flathub
download them from there.

**These are placeholders.** They were taken from a development build in a
nested KWin session with a fresh configuration, showing generated sample
images and a generated comic archive. Replace them with real screenshots
before the Flathub submission.

When you replace or add one:

- keep the size in the metainfo's `width`/`height` in step with the image
  (`ketupaview_packaging_contract_tests` checks this);
- use PNG, ideally 16:9 or 16:10 and at least 1248×702 (Flathub's guidance);
- show only KetupaView's own window and content you may publish; no personal
  files, paths or other applications;
- keep the files small: they stay in the Git history after they are replaced.

`readme-light-dark.webp` is a real screenshot used only at the top of the
project [README](../../README.md); the metainfo does not link it.

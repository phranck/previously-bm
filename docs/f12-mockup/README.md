# The F12 menu's mockup

The F12 menu as phranck approved it on October 30, 2026 (P005), which the kernel's drawing (`interface/nextstep/`, P066) and the menu's panels (P068) are built after. `desk.html` is the view at 800 by 600, and `index.html` shows it at one and a half times its size.

The messages why the NeXT stopped, which stand on the desk without the menu, phranck approved on November 1, 2026 (P068). The page shows one when it is sent `{ message: "switched-off" }`, `"halted"` or `"stopped"` (`window.postMessage`). `"no-start-disk"`, `"no-start-optical-disk"` and `"no-start-floppy-disk"` show the message before the NeXT starts from SCSI Disk, Optical Disk or Floppy Disk while no drive of that kind holds a disk. Each names its drive and offers the same next step without predicting the ROM's response (P121).

`boot.html` shows the boot screen the Display panel sets, running on a screen of 1024 by 600, 1280 by 720 or 1920 by 1080 (P111). It moves the board as the kernel does: in from the left at full speed with a short brake before the middle, slowly past the middle for the time set, and out to the right, gathering speed. Its speed streaks are as long as the board is fast. Under it stands the wordmark (issue 786 of the Linux edition), set in Bitcount Grid Single, which the page loads from Google Fonts.

`notify.html` shows the notifications the kernel puts over the NeXT's picture, the admin's address with its code on a line of its own while the admin is unclaimed, and without the code when the page is opened with `?claimed`, a missing disk and a notice of Previous's, as the kit's `nx-notifications` beside NeXTSTEP's dock, on a grab of NeXTSTEP 3.3 at its own 1120 by 832 (P119). Choose ROM... opens from the Machine panel's button in `desk.html` (P118), which phranck approved on November 3, 2026. Both are shown to phranck before they are built, as is Insert Disk..., which browses the card's folders as NeXTSTEP's Open panel does (P116).

The pages read the admin's kit beside them, so they are served from a folder that also holds these, linked to the files of this repository. Run it from the repository's root:

```bash
folder=$(mktemp -d)
cp docs/f12-mockup/*.html "$folder"
for name in admin/interface/app.css admin/interface/nextstep.css admin/interface/nextstep.js admin/web/parts admin/web/fonts design/grabs; do
  ln -s "$PWD/$name" "$folder/$(basename "$name")"
done
python3 -m http.server 8765 --directory "$folder"
```

phranck approved it with TeX Gyre Heros drawn smoothed, which the kit ships itself; a later kit draws what has changed in it since.

## Where the kernel takes its places from

The kernel draws every part where WebKit lays it out in `desk.html`. Each part that shows or changes a value carries a `data-f12` attribute naming it. `tools/f12-mockup/measure.mjs` opens each panel, the Machine panel on a station and on a cube with and without a NeXTdimension, the questions Restart NeXT, Restart Previously, Power Off and Eject ask, Insert Disk...'s, New Blank Disk...'s and Choose ROM...'s panels and the six messages in WebKit at 800 by 600 and writes every part's box into `layout.json`, and the words of each attention panel. It opens `notify.html` at the NeXT's own 1120 by 832 as well, once as it opens and once with `?claimed`, and writes each notification's boxes, the lines its message wraps into, and its words with the sample in them that the kernel fills in (`window.notices` in the page). The build turns that file into `build/generated/prvsly_f12_layout.hpp` (`scripts/build/f12_layout.py`), so no place, no question, no message and no notification is copied by hand.

After a change to `desk.html` or to the kit, measure again while the folder above is served:

```bash
npm install --prefix tools/f12-mockup
node tools/f12-mockup/measure.mjs http://localhost:8765 docs/f12-mockup/layout.json
```

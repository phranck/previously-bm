# The Cockpit's mockup

The Cockpit as phranck approved it on October 30, 2026 (P005), which the kernel's drawing (`interface/nextstep/`, P066) and the menu's panels (P068) are built after. `desk.html` is the view at 800 by 600, and `index.html` shows it at one and a half times its size. phranck approved the Administration panel, with the web UI, its address at start, UTCP and the admin password, on November 20, 2026 (#174). The Cooling panel sets whether the fan holds a temperature or switches on and off, and its temperatures, and the menu shows it only on a board with a fan connector (#258, #708).

Several panels stay open at once and overlap (#732). The one in front is the key window, drawn with a black title bar and the others behind it with a dark gray one, and the menu's lit entry is its entry. Choosing an entry or clicking into a panel behind brings that panel to the front, and that first click does nothing else. Escape or a panel's close button closes it, and the panel behind it is then the key window. The page shows Info and the Machine panel moved over it when it is sent `{ overlap: true }`.

The messages why the NeXT stopped, which stand on the desk without the menu, phranck approved on November 1, 2026 (P068). The page shows one when it is sent `{ message: "switched-off" }`, `"halted"` or `"stopped"` (`window.postMessage`). `"no-start-disk"`, `"no-start-optical-disk"` and `"no-start-floppy-disk"` show the message before the NeXT starts from SCSI Disk, Optical Disk or Floppy Disk while no drive of that kind holds a disk. Each names its drive and offers the same next step without predicting the ROM's response (P121).

The first start's messages, which phranck approved for #778, show while a card Raspberry Pi Imager wrote fetches its system: `"fs-waiting"` while it waits for the network, `"fs-fetching"` and `"fs-unpacking"` with a progress bar under the first paragraph, `"fs-no-network"` without an Ethernet cable and Wi-Fi settings, `"fs-no-wifi"` when the Pi has not joined its Wi-Fi network within a minute, and `"fs-failed"`. None names the source the system comes from. The bar is a sunken well, white, 14 pixels high, filled with #555 from the left (`bar()` in the page).

`boot.html` shows the boot screen the Startup panel's *Custom Boot-Screen* switches on, at its *Duration*'s default of 4 seconds, running on a screen of 1024 by 600, 1280 by 720, 1920 by 1080 or 2048 by 1536 (#450). It lays out and fades the NeXT's photo from `interface/boot/photos` and the kit's wordmark on their gradient as the kernel does (`core/boot/`), the NeXTcube for the NeXT Computer and the NeXTcube and the NeXTstation for every NeXTstation.

`notify.html` shows the notifications the kernel puts over the NeXT's picture, the admin's address with its code on a line of its own while the admin is unclaimed, and without the code when the page is opened with `?claimed`, a missing disk and a notice of Previous's, as the kit's `nx-notifications` beside NeXTSTEP's dock, on a grab of NeXTSTEP 3.3 at its own 1120 by 832 (P119). Choose ROM... opens from the Machine panel's button in `desk.html` (P118), which phranck approved on November 3, 2026. Both are shown to phranck before they are built, as is Insert Disk..., which browses the card's folders as NeXTSTEP's Open panel does (P116).

The pages read the admin's kit beside them, so they are served from a folder that also holds these, linked to the files of this repository. Run it from the repository's root:

```bash
folder=$(mktemp -d)
cp docs/f12-mockup/*.html "$folder"
for name in previously-admin/interface/app.css previously-admin/interface/nextstep.css previously-admin/interface/nextstep.js previously-admin/web/parts previously-admin/web/fonts previously-admin/design/grabs interface/boot/photos interface/f12/map; do
  ln -s "$PWD/$name" "$folder/$(basename "$name")"
done
python3 -m http.server 8765 --directory "$folder"
```

phranck approved it with TeX Gyre Heros drawn smoothed, which the kit ships itself; a later kit draws what has changed in it since.

## Where the kernel takes its places from

The kernel draws every part where WebKit lays it out in `desk.html`. Each part that shows or changes a value carries a `data-f12` attribute naming it. `tools/f12-mockup/measure.mjs` opens each panel, the Machine panel on a station and on a cube with and without a NeXTdimension, each of these three once more with the ARM switch a board that boosts shows, the questions Restart NeXT, Restart Previously, Power Off, Eject and Set Password... ask, the alert Passwords Differ, Insert Disk...'s, New Blank Disk...'s and Choose ROM...'s panels and the twelve messages in WebKit at 800 by 600 and writes every part's box into `layout.json`, and the words of each attention panel. Under the board's drawing, the Info panel names the product. Its rows Version and Cockpit hold the product's release and the Cockpit's own, and the kernel fills all three from `scripts/build/version.py`. It writes the words of each menu entry too, each slider's unit, steps and tick marks, and the names of each list's rows, which `interface/f12/menu_layout_test.cpp` holds against the menu's structure. It opens `notify.html` at the NeXT's own 1120 by 832 as well, once as it opens and once with `?claimed`, and writes each notification's boxes, the lines its message wraps into, and its words with the sample in them that the kernel fills in (`window.notices` in the page). The build turns that file into `build/generated/prvsly_f12_layout.hpp` (`scripts/build/f12_layout.py`), so no place, no question, no message and no notification is copied by hand.

After a change to `desk.html` or to the kit, measure again while the folder above is served:

```bash
npm install --prefix tools/f12-mockup
node tools/f12-mockup/measure.mjs http://localhost:8765 docs/f12-mockup/layout.json
```

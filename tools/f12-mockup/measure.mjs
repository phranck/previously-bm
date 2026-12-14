// Measures the Cockpit's mockup (docs/f12-mockup/desk.html) in WebKit at
// 800 by 600 and writes where every part of it stands, which
// scripts/build/f12_layout.py turns into the kernel's layout:
//
//   npm install --prefix tools/f12-mockup
//   node tools/f12-mockup/measure.mjs URL docs/f12-mockup/layout.json
//
// URL serves desk.html beside the admin's kit, as docs/f12-mockup/README.md
// says. The Playwright it runs in is the one package.json pins, the version
// the kit's parts were measured with. The menu, every panel, the five
// questions, the alert Set Password... shows where its two entries differ,
// Insert Disk...'s, New Blank Disk...'s and Choose ROM...'s panels,
// the three messages why the NeXT stopped and the three before it starts from
// a disk no drive holds are measured, the attention panels with their words.
// So are the notifications of notify.html, at the NeXT's own 1120 by 832,
// which the kernel draws into the NeXT's picture, with their words and the
// sample in each that the kernel fills in, the admin's unclaimed and claimed.
// The menu's entries come with their words, a slider with its unit, its
// steps' figures and its tick marks, and a list with its rows' first words.
// A row of lamps (nx-leds) and a chart of them (nx-chart) come with the box
// of every lamp, so the kernel lights them where WebKit placed them.
// Each part is told by its class, and a part that shows or changes a
// value by its data-f12 attribute: a Setting's name, a Setting and an
// option's index ("Output:1"), or an Action's name; a thing on a shelf by
// the shelf's Setting and its place on it. A note under a switch
// carries the switch's key and its words for on and for off (data-on,
// data-off); a note under an entry carries the entry's key, so the kernel
// can give it words of its own at run time.
import { webkit } from 'playwright';
import { writeFileSync } from 'node:fs';

const [base, out] = process.argv.slice(2);
const browser = await webkit.launch();
const page = await browser.newPage({ viewport: { width: 800, height: 600 } });
await page.goto(`${base}/desk.html`);
await page.evaluate(() => document.fonts.ready);
await page.waitForTimeout(300);

// Every part of the element a selector names, in the order the page has them.
const parts = (selector) => page.evaluate((selector) => {
  const box = (element) => {
    const rect = element.getBoundingClientRect();
    return [rect.x, rect.y, rect.width, rect.height].map((value) => +value.toFixed(3));
  };
  const shown = (element) => element.getClientRects().length > 0 && getComputedStyle(element).visibility !== 'hidden';
  const text = (element) => element.textContent.trim().replace(/\s+/g, ' ');
  const root = document.querySelector(selector);
  const found = [];
  const add = (part) => found.push(part);
  // A browser is one part, its box the whole: its columns, titles and rows
  // are the kit's tokens, which the kernel lays out itself.
  const browsers = [...root.querySelectorAll('nx-scroller.browser')];
  for (const element of root.querySelectorAll('*')) {
    if (!shown(element)) continue;
    if (browsers.some((browser) => browser !== element && browser.contains(element))) continue;
    // A window's title bar and its close box are the kit's, which the kernel
    // draws itself from the window's frame and title.
    if (element.closest('.titlebar')) continue;
    // A pop-up list and a map are one part each: the kernel draws the
    // pop-up's label, mark and list and the map's picture and band itself.
    if (!element.matches('nx-popup, .world-map') && element.closest('nx-popup, .world-map')) continue;
    const key = element.dataset.f12 ?? '';
    if (element.matches('nx-popup')) {
      // A pop-up list: its button as its box.
      add({ kind: 'popup', box: box(element.querySelector('.popup-button')), key });
    } else if (element.matches('.world-map')) {
      // A map: its sunken bezel as its box, the picture inside as its content.
      add({ kind: 'map', box: box(element), key, content: box(element.querySelector('img')) });
    } else if (element.matches('nx-scroller.browser')) {
      add({ kind: 'browser', box: box(element), key });
    } else if (element.matches('fieldset.group')) {
      const legend = element.querySelector(':scope > legend');
      add({ kind: 'group', box: box(element), text: legend ? text(legend) : '', key: legend?.dataset.f12 ?? '',
            legend: legend ? box(legend) : null });
    } else if (element.matches('label.two-state')) {
      const input = element.querySelector('input');
      add({ kind: input.type === 'radio' ? 'radio' : 'switch', box: box(element), key: input.dataset.f12 ?? '',
            text: text(element.querySelector('span')) });
    } else if (element.matches('nx-slider')) {
      // A slider: its unit beside the trough as its words, and each step's
      // figure and tick mark, which the page's script gives it and the kit's
      // NxSlider keeps in `steps` and `words` (its `options` and `says` only
      // set them).
      const steps = element.steps ?? [];
      add({ kind: 'slider', box: box(element), key, text: element.words ?? '',
            words: steps.map((step) => step.label), ticks: steps.map((step) => step.tick) });
    } else if (element.matches('.slid > .figure')) {
      add({ kind: 'figure', box: box(element), key });
    } else if (element.matches('nx-shelf[data-f12] > nx-thing')) {
      // A thing on a shelf bound to a value: the option it stands for, its
      // whole box, the two halves of its mark, the slot and the name, and
      // the words under the name.
      const shelf = element.parentElement;
      add({ kind: 'thing', box: box(element), key: `${shelf.dataset.f12}:${[...shelf.children].indexOf(element)}`,
            text: element.getAttribute('label') ?? '', marks: [box(element.querySelector('.slot')), box(element.querySelector('.name'))],
            caption: box(element.querySelector('.cpu')) });
    } else if (element.matches('nx-scroller')) {
      const options = element.querySelector('.options');
      // A list: each row's box, and the words it begins with, a drive's or a
      // network's name.
      add({ kind: 'list', box: box(element), key: options.dataset.f12 ?? '', content: box(options),
            rows: [...options.children].map(box), words: [...options.children].map((row) => text(row.firstElementChild ?? row)) });
    } else if (element.matches('nx-leds')) {
      // A row of lamps: its sunken field as its box, each lamp's box from the
      // left, and its figure beside it with its words.
      add({ kind: 'leds', box: box(element.querySelector('.lamps')), key, text: text(element.querySelector('.says')),
            lamps: [...element.querySelectorAll('.led')].map(box), caption: box(element.querySelector('.says')) });
    } else if (element.matches('nx-chart')) {
      // A chart: its sunken field as its box, and every lamp's box, column by
      // column from the left, each column's from the bottom.
      const columns = [...element.querySelectorAll('.column')];
      const lamps = columns.flatMap((column) => [...column.querySelectorAll('.led')]
        .sort((one, other) => other.getBoundingClientRect().y - one.getBoundingClientRect().y));
      add({ kind: 'chart', box: box(element.querySelector('.field')), key, lamps: lamps.map(box) });
    } else if (element.matches('nx-field')) {
      add({ kind: 'reading', box: box(element), key, text: text(element) });
    } else if (element.matches('nx-row > label, .pair > b')) {
      add({ kind: element.matches('nx-row > label') ? 'row-label' : 'label', box: box(element), text: text(element) });
    } else if (element.matches('input.entry')) {
      add({ kind: 'entry', box: box(element), key, text: element.placeholder });
    } else if (element.matches('button')) {
      add({ kind: 'button', box: box(element), key, text: text(element) });
    } else if (element.matches('p.note[data-on]')) {
      // A switch's note: its words for on and for off, and the switch's key.
      add({ kind: 'note', box: box(element), key, text: element.dataset.on, off: element.dataset.off });
    } else if (element.matches('p.note')) {
      add({ kind: 'note', box: box(element), key, text: text(element) });
    } else if (element.matches('.naming > .icon')) {
      // Its picture's name, out of the kit's `var(--name)` the panel set.
      add({ kind: 'icon', box: box(element), text: element.style.backgroundImage.match(/--([\w-]+)/)?.[1] ?? '' });
    } else if (element.matches('.naming .name')) {
      add({ kind: 'name', box: box(element), text: text(element) });
    } else if (element.matches('.naming .subtitle')) {
      add({ kind: 'subtitle', box: box(element), text: text(element) });
    } else if (element.matches('.lines > p')) {
      add({ kind: 'line', box: box(element), text: text(element) });
    } else if (element.matches('nx-ask .panel > .pane')) {
      add({ kind: 'pane', box: box(element) });
    } else if (element.matches('nx-portrait')) {
      const caption = element.querySelector('.caption');
      add({ kind: 'portrait', box: box(element), icon: box(element.querySelector('.icon')), caption: box(caption),
            key: caption.dataset.f12 ?? '' });
    }
  }
  const window = root.closest('nx-window, nx-ask .panel') ?? root;
  return { frame: box(window), title: window.querySelector('.titlebar .title')?.textContent.trim() ?? '', parts: found };
}, selector);

const open = (name) => page.evaluate((name) => window.postMessage({ open: name }, '*'), name);

const layout = { kit: 'previously-admin/interface as served', view: [800, 600], panels: {} };
layout.menu = await page.evaluate(() => {
  const box = (element) => {
    const rect = element.getBoundingClientRect();
    return [rect.x, rect.y, rect.width, rect.height].map((value) => +value.toFixed(3));
  };
  const menu = document.querySelector('nx-menu');
  const items = [...menu.querySelectorAll('nx-menu-item')];
  return { frame: box(menu), entries: items.map(box), words: items.map((item) => item.textContent.trim().replace(/\s+/g, ' ')) };
});
for (const panel of ['Info', 'Disks', 'Machine', 'Startup', 'Display', 'Sound', 'KeyboardMouse', 'Network', 'Administration', 'Cooling', 'Emmc']) {
  await open(`f12-${panel.toLowerCase()}`);
  if (panel === 'Machine') {
    // A cube without the board: its switch is shown, its group is not.
    await page.evaluate(() => document.getElementById('machines').children[1].click());
  }
  await page.waitForTimeout(250);
  layout.panels[panel] = await parts(`nx-window[data-f12="${panel}"]`);
}
for (const [mode, name] of [[1, 'EmmcSingle'], [2, 'EmmcMultiple'], [3, 'EmmcFull']]) {
  await page.evaluate(mode => mode === 3 ? previewEmmc(true) : document.querySelectorAll('input[name="use"]')[mode].click(), mode);
  await page.waitForTimeout(250);
  layout.panels[name] = await parts('nx-window[data-f12="Emmc"]');
}
// The Disks panel showing an optical drive: Drive Connected in place of the kinds.
await open('f12-disks');
await page.waitForTimeout(150);
await page.evaluate(() => {
  const list = document.getElementById('drives');
  list.children[7].click();
});
await page.waitForTimeout(250);
layout.panels.DisksOtherDrive = await parts('nx-window[data-f12="Disks"]');
// A station has no switch, then a cube holding a NeXTdimension has both.
await open('f12-machine');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('machines').children[2].click());
await page.waitForTimeout(250);
layout.panels.MachineStation = await parts('nx-window[data-f12="Machine"]');
await page.evaluate(() => {
  document.getElementById('machines').children[1].click();
  document.getElementById('dimension').click();
});
await page.waitForTimeout(250);
layout.panels.MachineDimension = await parts('nx-window[data-f12="Machine"]');
// The same three on a board that boosts, its ARM switch under Ethernet Connected.
await page.evaluate(() => { document.getElementById('arm-boost').hidden = false; });
await page.waitForTimeout(250);
layout.panels.MachineDimensionBoost = await parts('nx-window[data-f12="Machine"]');
await page.evaluate(() => document.getElementById('dimension').click());
await page.waitForTimeout(250);
layout.panels.MachineBoost = await parts('nx-window[data-f12="Machine"]');
await page.evaluate(() => document.getElementById('machines').children[2].click());
await page.waitForTimeout(250);
layout.panels.MachineStationBoost = await parts('nx-window[data-f12="Machine"]');

// A fresh page, as an attention panel stays until it is answered.
const reload = async () => {
  await page.goto(`${base}/desk.html`);
  await page.evaluate(() => document.fonts.ready);
  await page.waitForTimeout(300);
};
// The questions asked before an entry or a button acts, with their words:
// Restart NeXT's, Restart Previously's and Power Off's, Eject's in the Disks
// panel and Set Password...'s in the Administration panel.
layout.questions = {};
await reload();
await open('f12-emmc');
await page.waitForTimeout(250);
await page.evaluate(() => {
  document.querySelectorAll('input[name="use"]')[2].click();
  document.getElementById('emmc-apply').click();
});
await page.waitForTimeout(250);
layout.questions['apply-emmc'] = await parts('nx-ask .panel');
for (const entry of ['restart-next', 'restart-previously', 'power-off']) {
  await reload();
  await open(entry);
  await page.waitForTimeout(250);
  layout.questions[entry] = await parts('nx-ask .panel');
}
await reload();
await open('f12-disks');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('eject').click());
await page.waitForTimeout(250);
layout.questions.eject = await parts('nx-ask .panel');
await reload();
await open('f12-administration');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('set-admin-password').click());
await page.waitForTimeout(250);
layout.questions['set-admin-password'] = await parts('nx-ask .panel');
// The alert Set Password... shows in place of its question where Repeat
// Password differs from New Password, with OK alone.
await reload();
await open('f12-administration');
await page.waitForTimeout(150);
await page.evaluate(() => {
  document.querySelector('[data-f12="AdminPasswordAgain"]').value = 'other password';
  document.getElementById('set-admin-password').click();
});
await page.waitForTimeout(250);
layout.questions['admin-passwords-differ'] = await parts('nx-ask .panel');
// The panels that offer something to choose before they act, with their
// words: Insert Disk...'s browser, New Blank Disk...'s list of sizes and
// Choose ROM...'s list of the card's ROMs.
layout.choosers = {};
await reload();
await open('f12-disks');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('insert').click());
await page.waitForTimeout(300);
layout.choosers['insert-disk'] = await parts('nx-ask .panel');
await reload();
await open('f12-disks');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('new-blank').click());
await page.waitForTimeout(300);
layout.choosers['new-blank-disk'] = await parts('nx-ask .panel');
await reload();
await open('f12-machine');
await page.waitForTimeout(150);
await page.evaluate(() => document.getElementById('choose-rom').click());
await page.waitForTimeout(300);
layout.choosers['choose-rom'] = await parts('nx-ask .panel');
// The messages why the NeXT stopped and the ones before it starts from a disk
// no drive holds, each on a page of its own, as a message hides the menu for
// good.
layout.messages = {};
for (const message of ['switched-off', 'halted', 'stopped', 'no-start-disk', 'no-start-optical-disk', 'no-start-floppy-disk']) {
  await reload();
  await page.evaluate((message) => window.postMessage({ message }, '*'), message);
  await page.waitForTimeout(250);
  layout.messages[message] = await parts('nx-ask .panel');
}
// The notifications over the NeXT's picture, on a page at the NeXT's own size:
// the stack's box, and each notification's frame, close button, sign,
// headline and message, every line of the message as the box of its words,
// and its words as notify.html gives them, a code the kernel fills in
// among them. The page shows the admin unclaimed as it opens, and claimed
// with CLAIMED, so it is measured both ways: the stack and every
// notification as it opens, and those it only shows claimed from there.
// The query notify.html shows the admin claimed with.
const CLAIMED = '?claimed';
const notifying = await browser.newPage({ viewport: { width: 1120, height: 832 } });
// The stack and the notifications notify.html shows, opened with a query.
const notifications = async (query) => {
  await notifying.goto(`${base}/notify.html${query}`);
  await notifying.evaluate(() => document.fonts.ready);
  await notifying.waitForTimeout(300);
  return notifying.evaluate(() => {
    const box = (element) => {
      const rect = element.getBoundingClientRect();
      return [rect.x, rect.y, rect.width, rect.height].map((value) => +value.toFixed(3));
    };
    // A message's lines, each the box of its words: the rects of its text,
    // those on one row joined, since a kept line break has a rect of its own
    // at the end of the row it ends.
    const lineBoxes = (rects) => {
      const rows = [];
      for (const rect of rects) {
        const row = rows.at(-1);
        if (row && row.y === rect.y) {
          const right = Math.max(row.x + row.width, rect.x + rect.width);
          row.x = Math.min(row.x, rect.x);
          row.width = right - row.x;
        } else {
          rows.push({ x: rect.x, y: rect.y, width: rect.width, height: rect.height });
        }
      }
      return rows.map((row) => [row.x, row.y, row.width, row.height].map((value) => +value.toFixed(3)));
    };
    const stack = document.querySelector('nx-notifications');
    const notices = {};
    for (const words of window.notices) {
      const shown = stack.querySelector(`nx-notification[data-name="${words.name}"]`);
      if (!shown) continue;
      const message = shown.querySelector('.message');
      const range = document.createRange();
      range.selectNodeContents(message);
      notices[words.name] = {
        art: words.art, headline: words.headline, message: words.message, sample: words.sample, code: words.code ?? '',
        frame: box(shown), close: box(shown.querySelector('.close')), sign: box(shown.querySelector('.sign')),
        headline_box: box(shown.querySelector('.headline')), message_box: box(message),
        lines: lineBoxes([...range.getClientRects()]),
      };
    }
    return { view: [window.innerWidth, window.innerHeight], stack: box(stack), notices };
  });
};
const opened = await notifications('');
const claimed = await notifications(CLAIMED);
for (const [name, notice] of Object.entries(claimed.notices)) {
  if (!(name in opened.notices)) opened.notices[name] = notice;
}
layout.notifications = opened;
writeFileSync(out, JSON.stringify(layout, null, 1) + '\n');
await browser.close();

/**
 * The Installer on a backend that takes its requests and on one that does
 * not, as `capabilities.setup` in the setup and the status says it: the
 * kernel's admin answers false, and the Python service true.
 *
 * Where nothing is taken, the five buttons that would POST /api/setup are not
 * there, the window says why, and nothing is sent even where a request is
 * asked for, while the list of systems and Activate, which starts a system
 * through POST /api/disk, stay. The tests run in order on one page with the
 * Installer open, because what the backend offers is the page's state.
 */
import { mock, test } from "node:test";
import assert from "node:assert/strict";

import { answering, json, layThePage, never, settled } from "./page.js";

/** The buttons that send POST /api/setup, by id. */
const REQUEST_BUTTONS = [
  "installer-install", "installer-update", "installer-remove",
  "installer-fetch", "installer-forget",
];

/**
 * A setup as GET /api/setup answers it.
 * @param {{terminal: boolean, setup: boolean} | undefined} capabilities - Its
 *   member, or undefined for an older Python service, which names none.
 * @returns {object} The setup: the emulator here with something newer to
 *   install, one system on the card, nothing running.
 */
function setupWith(capabilities) {
  return {
    systems: [
      { identifier: "nextstep-3.3", name: "NeXTSTEP 3.3", size: 60508875, unpacked: 2012774400, here: true, booting: true },
      { identifier: "openstep-4.2", name: "OPENSTEP 4.2", size: 75010299, unpacked: 2012774400, here: false, booting: false },
    ],
    default: "nextstep-3.3",
    emulator: { here: true, version: "4.3", newest: "4.4", newer: true },
    needs: 2512774400,
    room: 8000000000,
    progress: null,
    ...(capabilities ? { capabilities } : {}),
  };
}

/**
 * A status as GET /api/status answers it.
 * @param {{terminal: boolean, setup: boolean}} capabilities - Its member.
 * @returns {object} The status: a machine that is set up and stopped.
 */
function statusWith(capabilities) {
  return {
    running: false, held: false, console_active: true, uptime_seconds: null,
    boot: "the-boot", configuration: null, error: "not read in this test",
    file: { changed_at: null, newer_than_the_machine: false, written_by_us: true },
    ready: { emulator: true, system: true, configuration: true, set_up: true },
    capabilities,
  };
}

/** The member as the kernel's admin answers it. */
const NONE = { terminal: false, setup: false };

/** The member as the Python service answers it. */
const BOTH = { terminal: true, setup: true };

/** What the setup and the status say now, which each test sets. */
let setup = setupWith(NONE);
let status = statusWith(NONE);

/** Every POST the page sent, by its route. */
const posted = [];

mock.timers.enable({ apis: ["setInterval"] });

answering(async (route, options) => {
  if (/** @type {{method?: string}} */ (options ?? {}).method === "POST") {
    posted.push(route);
    return json({ ok: true, reason: "setup.asked", job: "install", ...setup });
  }
  if (route.startsWith("/api/setup")) return json(setup);
  if (route.startsWith("/api/status")) return json(status);
  return never();
});

layThePage();
const installer = await import("../../interface/app/installer.js");
const { refresh } = await import("../../interface/app/status.js");
const { t } = await import("../../interface/strings.js");

installer.wireTheInstaller();
const installerWindow = /** @type {import("../../interface/nextstep.js").NxWindow} */ (
  document.querySelector('nx-window[name="installer"]'));

/** @returns {string[]} The ids of the request buttons that are there. */
function requestButtonsShown() {
  return REQUEST_BUTTONS.filter((id) => !document.getElementById(id)?.hidden);
}

/** @returns {string} What the emulator's group says about its buttons. */
function emulatorNote() {
  return document.getElementById("installer-emulator-note")?.textContent ?? "";
}

test("on a backend that takes no requests, the five buttons are gone, the window says why, and nothing is sent", async () => {
  await refresh();
  installerWindow.open();
  await settled();

  assert.deepEqual(requestButtonsShown(), []);
  assert.equal(emulatorNote(), t("installer.no-requests"));
  assert.equal(document.getElementById("installer-activate")?.hidden, false, "Activate went with them");
  assert.equal(document.querySelectorAll("#installer-systems .system").length, 2, "the list of systems went with them");

  await installer.askTheInstaller(installer.Install.Emulator);
  assert.deepEqual(posted, []);
});

test("once the setup says requests are taken, the buttons are back and a request is sent", async () => {
  setup = setupWith(BOTH);
  await installer.refreshTheInstaller();

  assert.deepEqual(requestButtonsShown(), REQUEST_BUTTONS);
  assert.notEqual(emulatorNote(), t("installer.no-requests"));

  await installer.askTheInstaller(installer.Install.Newest);
  assert.deepEqual(posted, [installer.SETUP]);
});

test("a status that says requests are no longer taken takes the buttons away while the window is open", async () => {
  status = statusWith(NONE);
  setup = setupWith(NONE);
  await refresh();

  assert.deepEqual(requestButtonsShown(), []);
  assert.equal(emulatorNote(), t("installer.no-requests"));
  await installer.askTheInstaller(installer.Install.Away);
  assert.deepEqual(posted, [installer.SETUP], "a request went to a backend that takes none");
});

test("a setup that names no capabilities, as an older Python service answers, takes requests", async () => {
  setup = setupWith(undefined);
  await installer.refreshTheInstaller();

  assert.deepEqual(requestButtonsShown(), REQUEST_BUTTONS);
});

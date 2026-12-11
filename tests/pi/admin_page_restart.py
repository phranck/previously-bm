#!/usr/bin/env python3
"""Watches a Pi's web admin in headless WebKit through one restart of the Pi.

    admin_page_restart.py HOST WAY --who NAME

HOST is one of the test Pis (tests/pi/pilock.py), and NAME the session that
holds its lease, as pilock.py run gives it:

    pilock.py run --who NAME --host next4 -- \
        admin/.venv/bin/python3 tests/pi/admin_page_restart.py next4 workspace --who NAME

WAY is how the Pi is restarted, one of WAYS:

- `f12`: Restart Previously in the Control Board, which the kernel announces in the
  status member `power`;
- `workspace`: NeXTSTEP's Power panel, then Restart Previously in the Switched
  Off message, which takes the Pi away before any status can announce it.
  F12 is pressed once the page has read a status that shows the NeXT switched
  off, as it has by the time a person has read the message;
- `page`: the Raspberry Pi window's Restart button, clicked in the page.

The script signs in over the API with the test admin password
(`testloop.another_session()`), hands that session's cookie to the browser,
opens the Activity window and restarts the Pi. It asserts that the page's busy
lines say the words WAYS gives for that way, that the Pi answers from a new
boot and shows the Workspace, that the band goes, that the page asks for
nothing and is refused nothing, and that the Activity window reads on after
the Workspace shows. It ends its session and exits 0 when all of that holds,
and 1 with the measured times otherwise.

Playwright with its WebKit build is needed besides Python's standard library,
as for admin/browser (`make -C admin browser`), so it runs under
`admin/.venv/bin/python3`.
"""

import hashlib
import json
import sys
import time

from playwright.sync_api import TimeoutError as PlaywrightTimeout, sync_playwright
import checks
import testloop

#: What the busy lines say while the Pi restarts, by WAY, in the page's English
#: catalog: `busy.board-restart` for a restart the kernel announces or the page
#: asks for, `busy.board-restart-or-off` for one the Switched Off message sets
#: off, which no status announces.
WAYS = {
    "f12": "NeXTSTEP shuts down, then the Pi restarts",
    "workspace": "The Pi restarts or switches off",
    "page": "NeXTSTEP shuts down, then the Pi restarts",
}

#: The size of the page, in CSS pixels, large enough for the desk's desktop layout.
WINDOW = {"width": 1700, "height": 1150}

#: The language the browser asks for, so the page speaks the catalog WAYS quotes.
LOCALE = "en-US"

#: The page's own path on the admin.
PAGE_PATH = "/"

#: How long a window may take to open and draw what the Pi said, in milliseconds.
WAIT_MS = 15_000

#: Closes the panel that greets a first visit, where it is up.
CLOSE_GREETING = "document.querySelector('nx-ask[data-open]')?.close?.(true)"

#: Opens a window of the desk by its name.
OPEN_WINDOW = "(name) => document.querySelector(`nx-window[name=${name}]`).open()"

#: What the page shows that this script follows: the words of every busy line
#: that says something, the text of a panel that asks, and the Activity
#: window's text.
PAGE_STATE = """() => ({
  busy: [...document.querySelectorAll('.busy')].map((line) => line.textContent.trim()).filter(Boolean),
  ask: document.querySelector('nx-ask[data-open]')?.textContent.trim() ?? null,
  activity: document.querySelector('nx-window[name=activity]')?.textContent ?? '',
})"""

#: Clicks the Raspberry Pi window's Restart button.
PRESS_RESTART = "document.getElementById('pi-reboot').click()"

#: The button that confirms the question before the board restarts.
CONFIRM_RESTART = "nx-ask[data-open] button"

#: The words on that button.
RESTART_BUTTON = "Restart"

#: How often the page is read while the Pi restarts, in seconds. Every second,
#: so a band that shows only while the Pi is away is seen.
READ_EVERY_SECONDS = 1

#: How often the Pi's status is asked for a new boot, in seconds.
STATUS_EVERY_SECONDS = 2

#: How long the Pi may take from the restart to the Workspace, in seconds.
RESTART_SECONDS = 600

#: How long the Activity window is watched after the Workspace shows, in seconds.
AFTER_WORKSPACE_SECONDS = 30

#: How many different Activity readings that watch must see, so the window
#: reads on rather than standing on what the old boot last sent.
ACTIVITY_READINGS = 3

#: The status line of a refused request.
FORBIDDEN = 403

#: The end of the path the page reads the Pi's status from.
STATUS_PATH = "/api/status"

#: How long the page may take to read a status that shows the NeXT switched
#: off once Previous shows its Switched Off message, in seconds: three of the
#: page's status polls, `REFRESH_MS` (5000) in previously-admin/interface/app/pi.js.
PAGE_READS_SWITCHED_OFF_SECONDS = 15

#: When the script started, for the seconds each line it prints names.
STARTED = time.monotonic()


def note(what):
    """Prints WHAT with the seconds since the script started."""
    print("%7.2f %s" % (time.monotonic() - STARTED, what), flush=True)


def fingerprint(text):
    """@returns str, a short digest of TEXT, so readings can be counted without keeping them."""
    return hashlib.sha1(text.encode()).hexdigest()


def wait_until_the_page_reads_switched_off(page):
    """Waits until PAGE has read a status that shows the NeXT not running, as
    it has by the time a person has read the Switched Off message, since the
    page asks for the status every few seconds and the check answers the
    message within a fraction of a second.

    Raises SystemExit where no such status arrives within
    PAGE_READS_SWITCHED_OFF_SECONDS."""
    deadline = time.monotonic() + PAGE_READS_SWITCHED_OFF_SECONDS
    while (left := deadline - time.monotonic()) > 0:
        try:
            with page.expect_response(lambda answer: answer.url.endswith(STATUS_PATH), timeout=left * 1000) as reading:
                pass
        except PlaywrightTimeout:
            break
        answer = reading.value
        if answer.ok and answer.json().get("running") is False:
            note("the page read the NeXT switched off")
            return
    raise SystemExit("the page read no status with the NeXT switched off within %d s"
                     % PAGE_READS_SWITCHED_OFF_SECONDS)


def restart(page, host, who, way, model):
    """Restarts HOST the way WAY names, from PAGE for the page's own button,
    with WHO's lease and the NeXT MODEL the status named."""
    if way == "workspace":
        checks.restart_from_switched_off(host, who, model, lambda: wait_until_the_page_reads_switched_off(page))
    elif way == "f12":
        checks.restart_from_menu(host, model)
    else:
        page.evaluate(PRESS_RESTART)
        page.locator(CONFIRM_RESTART, has_text=RESTART_BUTTON).first.click(timeout=WAIT_MS)


def watch(page, host, cookie, way, boot_before):
    """Reads PAGE every READ_EVERY_SECONDS until the Workspace has shown for
    AFTER_WORKSPACE_SECONDS on the new boot of HOST, asked with COOKIE.

    @returns dict with the seconds from the restart until the busy lines said
      WAYS[WAY] (`said`), until the new boot answered (`back`), until the
      Workspace showed (`workspace`) and until the band went (`band_gone`),
      each None where it did not happen, the lines seen, the panels that
      asked, and the number of Activity readings after the Workspace."""
    words = WAYS[way]
    restarted = time.monotonic()
    found = {"said": None, "back": None, "workspace": None, "band_gone": None}
    lines, asks, readings = set(), set(), set()
    last_status = 0.0
    while time.monotonic() - restarted < RESTART_SECONDS:
        time.sleep(READ_EVERY_SECONDS)
        state = page.evaluate(PAGE_STATE)
        since = time.monotonic() - restarted
        lines.update(state["busy"])
        if state["ask"]:
            asks.add(state["ask"])
        if found["said"] is None and words in state["busy"]:
            found["said"] = since
            note("the page says: %s" % state["busy"])
        if found["back"] is None and time.monotonic() - last_status >= STATUS_EVERY_SECONDS:
            last_status = time.monotonic()
            answer = checks.signed_status(host, cookie)
            if answer and answer.get("boot") != boot_before:
                found["back"] = since
                note("new boot %s answers" % answer.get("boot"))
        if found["back"] is not None and found["workspace"] is None:
            try:
                if checks.workspace_shown(testloop.system_state(host)):
                    found["workspace"] = since
                    note("the Workspace shows")
            except testloop.TestLoopError:
                pass
        if found["workspace"] is not None:
            readings.add(fingerprint(state["activity"]))
            if found["band_gone"] is None and not state["busy"]:
                found["band_gone"] = since
            if since - found["workspace"] >= AFTER_WORKSPACE_SECONDS:
                break
    return {**found, "lines": sorted(lines), "asks": sorted(asks), "activity_readings": len(readings)}


def held(seen, refused):
    """@returns bool, whether SEEN, what watch() returned, and REFUSED, the
    requests refused on the way, are what the module's docstring asks."""
    return all(seen[point] is not None for point in ("said", "back", "workspace", "band_gone")) \
        and not seen["asks"] and not refused and seen["activity_readings"] >= ACTIVITY_READINGS


def run(host, who, way):
    """Watches the page of HOST through one restart the way WAY names, with WHO's lease.

    @returns bool, whether every check held."""
    cookie = testloop.another_session(host)
    try:
        status = checks.signed_status(host, cookie)
        if not checks.workspace_shown(testloop.system_state(host)):
            raise SystemExit("%s does not show the Workspace" % host)
        address, port = testloop.answering_address(host)
        base = "http://%s:%d" % (address, port)
        refused = []
        with sync_playwright() as playwright:
            browser = playwright.webkit.launch(headless=True)
            try:
                context = browser.new_context(viewport=WINDOW, locale=LOCALE)
                name, value = cookie.split(";", 1)[0].split("=", 1)
                context.add_cookies([{"name": name, "value": value, "url": base + PAGE_PATH}])
                page = context.new_page()
                page.on("response", lambda answer: refused.append(answer.url) if answer.status == FORBIDDEN else None)
                page.goto(base + PAGE_PATH)
                page.wait_for_load_state("load")
                page.evaluate(CLOSE_GREETING)
                page.evaluate(OPEN_WINDOW, "activity")
                note("%s: boot %s, restart %s" % (host, status["boot"], way))
                restart(page, host, who, way, status.get("model", ""))
                seen = watch(page, host, cookie, way, status["boot"])
            finally:
                browser.close()
    finally:
        testloop.sign_out(host, cookie)
    passed = held(seen, refused)
    print(json.dumps({"host": host, "way": way, "held": passed, **seen, "refused": refused}))
    return passed


def main(arguments):
    """Runs the check for the HOST and WAY ARGUMENTS name, for the session its --who names."""
    arguments, who = testloop.take_who(arguments)
    if len(arguments) != 2 or arguments[1] not in WAYS:
        sys.exit(__doc__)
    host, way = arguments
    testloop.require_lease(host, who)
    testloop.LEASES[host] = who
    sys.exit(0 if run(host, who, way) else 1)


if __name__ == "__main__":
    main(sys.argv[1:])

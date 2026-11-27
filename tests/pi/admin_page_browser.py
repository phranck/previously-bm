#!/usr/bin/env python3
"""Opens a Pi's web admin in headless WebKit and uses what its capabilities offer.

    admin_page_browser.py HOST

HOST is a Pi's name, such as next4.fritz.box. The script signs in with the
test admin password (`testloop.admin_password()`) over the API, so no password
is typed into the page, and hands the session cookie to the browser. Then it
checks:

- that /api/status says `software` and `dimension_rom` are offered;
- that Preferences shows the Software module, and that its package list is
  drawn from the Pi's catalog once the module is chosen;
- that the Config Editor shows the NeXTdimension ROM group, filled in from
  GET /api/dimension-rom.

It only reads and opens windows: it installs, downloads and saves nothing, so
the Pi's configuration and card are as they were. It exits 0 when every check
holds and raises AssertionError at the first that does not.
"""

import json
import sys
import urllib.request

from playwright.sync_api import sync_playwright
import testloop

#: The size of the page, in CSS pixels, large enough for the desk's desktop layout.
WINDOW = {"width": 1700, "height": 1150}

#: How long a window may take to open and draw what the Pi said, in milliseconds.
WAIT_MS = 15_000

#: How long one request to the Pi's API may take, in seconds.
REQUEST_SECONDS = 10

#: The capabilities this kernel's admin must offer, as /api/status names them.
OFFERED = ("software", "dimension_rom")

#: Closes the panel that greets a first visit, where it is up.
CLOSE_GREETING = "document.querySelector('nx-ask[data-open]')?.close?.(true)"

#: Opens a window of the desk by its name.
OPEN_WINDOW = "(name) => document.querySelector(`nx-window[name=${name}]`).open()"

#: The Software module's cell in the row of Preferences.
SOFTWARE_CELL = "nx-window[name='preferences'] .module[value='software']"

#: Whether the Software module's cell is offered, which it is only once the
#: status said `software`.
SOFTWARE_OFFERED = "(cell) => { const it = document.querySelector(cell); return Boolean(it) && !it.hidden; }"

#: How many entries the Software module's package list draws.
SOFTWARE_ROWS = "() => document.getElementById('software-list').children.length"

#: Whether the Config Editor's ROM group is shown and names the ROM's file.
ROM_GROUP_FILLED = """() => {
  const group = document.getElementById('editor-dimension-rom-group');
  const file = document.getElementById('editor-dimension-rom-file');
  return Boolean(group) && !group.hidden && Boolean(file?.textContent.trim());
}"""

#: What the ROM group shows: the file, the path and whether it is on the card.
ROM_GROUP_TEXT = """() => ['file', 'path', 'presence'].map(
  (part) => document.getElementById('editor-dimension-rom-' + part).textContent.trim())"""


def address_of(host):
    """@returns str, the admin's address on HOST, with its port."""
    return "http://%s:%d" % (host, testloop.DEFAULT_ADMIN_PORT)


def sign_in(address):
    """Signs in to the admin at ADDRESS with the test admin password.

    @returns (str, str), the session cookie's name and value.
    """
    request = urllib.request.Request(
        address + "/api/session",
        data=json.dumps({"password": testloop.admin_password()}).encode("utf-8"),
        headers={"Content-Type": "application/json", "Origin": address},
        method="POST")
    with urllib.request.urlopen(request, timeout=REQUEST_SECONDS) as response:
        cookie = response.headers.get("Set-Cookie").split(";", 1)[0]
    name, value = cookie.split("=", 1)
    return name, value


def capabilities_of(address):
    """@returns dict, the member `capabilities` of the admin's /api/status."""
    with urllib.request.urlopen(address + "/api/status", timeout=REQUEST_SECONDS) as response:
        return json.load(response)["capabilities"]


def check(host):
    """Runs every check of the module's docstring against HOST and prints what it saw."""
    address = address_of(host)
    capabilities = capabilities_of(address)
    for capability in OFFERED:
        assert capabilities.get(capability) is True, "%s offers no %s: %s" % (host, capability, capabilities)
    print("%s capabilities: %s" % (host, json.dumps(capabilities, sort_keys=True)))

    cookie_name, cookie_value = sign_in(address)
    with sync_playwright() as playwright:
        browser = playwright.webkit.launch(headless=True)
        try:
            context = browser.new_context(viewport=WINDOW)
            context.add_cookies([{"name": cookie_name, "value": cookie_value, "domain": host, "path": "/"}])
            page = context.new_page()
            page.goto(address)
            page.wait_for_load_state("networkidle")
            page.evaluate(CLOSE_GREETING)

            page.evaluate(OPEN_WINDOW, "preferences")
            page.wait_for_function(SOFTWARE_OFFERED, arg=SOFTWARE_CELL, timeout=WAIT_MS)
            page.click(SOFTWARE_CELL)
            page.wait_for_function("() => !document.getElementById('software-page').hidden", timeout=WAIT_MS)
            page.wait_for_function("(%s)() > 0" % SOFTWARE_ROWS, timeout=WAIT_MS)
            print("%s Preferences: Software module shown, %d catalog entries listed"
                  % (host, page.evaluate(SOFTWARE_ROWS)))

            page.evaluate(OPEN_WINDOW, "editor")
            page.wait_for_function(ROM_GROUP_FILLED, timeout=WAIT_MS)
            print("%s Config Editor: ROM group shown with %s" % (host, page.evaluate(ROM_GROUP_TEXT)))
            context.close()
        finally:
            browser.close()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    check(sys.argv[1])

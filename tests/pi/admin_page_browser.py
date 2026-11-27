#!/usr/bin/env python3
"""Opens a Pi's web admin in headless WebKit and uses what its capabilities offer.

    admin_page_browser.py HOST --who NAME

HOST is one of the test Pis (tests/pi/pilock.py), and NAME the session that
holds its lease, as pilock.py run gives it:

    pilock.py run --who NAME --host next4 -- tests/pi/admin_page_browser.py next4 --who NAME

The script signs in over the API with the test admin password
(`testloop.another_session()`), so no password is typed into the page, and
hands that session's cookie to the browser. Then it checks:

- that /api/status says `software` and `dimension_rom` are offered;
- that Preferences shows the Software module, and that its package list is
  drawn from the Pi's catalog once the module is chosen;
- that the Config Editor shows the NeXTdimension ROM group, filled in from
  GET /api/dimension-rom.

It only reads and opens windows: it installs, downloads and saves nothing, so
the Pi's configuration and card are as they were, and it ends its session. It
exits 0 when every check holds and raises AssertionError at the first that
does not.

Playwright with its WebKit build is needed besides Python's standard library,
as for admin/browser (`make -C admin browser`).
"""

import http.client
import json
import sys
import threading

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from playwright.sync_api import sync_playwright
import testloop

#: The address the proxy the browser goes through listens on.
LOOPBACK = "127.0.0.1"

#: How long the proxy waits for one answer of the admin, and for its own thread to end, in seconds.
PROXY_SECONDS = 20

#: The field that says how long a body is.
CONTENT_LENGTH = "Content-Length"

#: The fields of the browser's request the proxy sends on.
FORWARDED_HEADERS = ("Cookie", "Content-Type", "Origin", "Accept")

#: The fields of the admin's answer the proxy hands back, in lower case.
ANSWERED_HEADERS = ("content-type", "set-cookie", "cache-control", "content-security-policy")

#: The size of the page, in CSS pixels, large enough for the desk's desktop layout.
WINDOW = {"width": 1700, "height": 1150}

#: How long a window may take to open and draw what the Pi said, in milliseconds.
WAIT_MS = 15_000

#: The capabilities this kernel's admin must offer, as /api/status names them.
OFFERED = ("software", "dimension_rom")

#: The member of /api/status that holds them.
CAPABILITIES_MEMBER = "capabilities"

#: The page's own path on the admin.
PAGE_PATH = "/"

#: Closes the panel that greets a first visit, where it is up.
CLOSE_GREETING = "document.querySelector('nx-ask[data-open]')?.close?.(true)"

#: Opens a window of the desk by its name.
OPEN_WINDOW = "(name) => document.querySelector(`nx-window[name=${name}]`).open()"

#: The Software module's cell in the row of Preferences.
SOFTWARE_CELL = "nx-window[name='preferences'] .module[value='software']"

#: Whether the Software module's cell is offered, which it is only once the
#: status said `software`.
SOFTWARE_OFFERED = "(cell) => { const it = document.querySelector(cell); return Boolean(it) && !it.hidden; }"

#: Whether the Software module's page is the one shown.
SOFTWARE_PAGE_SHOWN = "() => !document.getElementById('software-page').hidden"

#: How many entries the Software module's package list draws.
SOFTWARE_ROWS = "() => document.getElementById('software-list').children.length"

#: Whether the package list draws at least one entry.
SOFTWARE_LISTED = "() => document.getElementById('software-list').children.length > 0"

#: An entry of the File Viewer, by the path it takes.
VIEWER_THING = '#file-viewer nx-thing[value="%s"]'

#: The Apps folder, and the Config Editor in it, which a double click starts on
#: the machine that is set, as a person starts it.
APPS_FOLDER = "/Apps"
EDITOR_APP = "/Apps/Config Editor.app"

#: Whether the Config Editor's ROM group is shown and names the ROM's file.
ROM_GROUP_FILLED = """() => {
  const group = document.getElementById('editor-dimension-rom-group');
  const file = document.getElementById('editor-dimension-rom-file');
  return Boolean(group) && !group.hidden && Boolean(file?.textContent.trim());
}"""

#: What the ROM group shows: the file, the path and whether it is on the card.
ROM_GROUP_TEXT = """() => ['file', 'path', 'presence'].map(
  (part) => document.getElementById('editor-dimension-rom-' + part).textContent.trim())"""


def browser_cookie(header, domain):
    """@returns dict, the Cookie HEADER `name=value` as Playwright's add_cookies() takes it for DOMAIN."""
    name, value = header.split(";", 1)[0].split("=", 1)
    return {"name": name, "value": value, "domain": domain, "path": PAGE_PATH}


def check_capabilities(host):
    """Asserts that HOST's /api/status offers every one of OFFERED, and prints the member."""
    capabilities = testloop.status(host)[CAPABILITIES_MEMBER]
    for capability in OFFERED:
        assert capabilities.get(capability) is True, "%s offers no %s: %s" % (host, capability, capabilities)
    print("%s capabilities: %s" % (host, json.dumps(capabilities, sort_keys=True)))


def proxy_to(host):
    """A handler class that forwards every request to HOST's admin with the
    Host and Origin a browser on HOST's own address sends, and hands back the
    answer as it came."""
    admin = testloop.answering(host)

    class Proxy(BaseHTTPRequestHandler):
        """Forwards one request to `admin` (proxy_to())."""

        def forward(self, method):
            """Sends this request on as METHOD and writes the admin's answer back."""
            length = int(self.headers.get(CONTENT_LENGTH, "0"))
            body = self.rfile.read(length) if length else None
            headers = {name: self.headers[name] for name in FORWARDED_HEADERS if self.headers.get(name) is not None}
            headers["Host"] = admin
            if "Origin" in headers:
                headers["Origin"] = "http://" + admin
            address, port = testloop.answering_address(host)
            connection = http.client.HTTPConnection(address, port, timeout=PROXY_SECONDS)
            try:
                connection.request(method, self.path, body=body, headers=headers)
                answer = connection.getresponse()
                data = answer.read()
                self.send_response(answer.status)
                for name, value in answer.getheaders():
                    if name.lower() in ANSWERED_HEADERS:
                        self.send_header(name, value)
                self.send_header(CONTENT_LENGTH, str(len(data)))
                self.end_headers()
                try:
                    self.wfile.write(data)
                except BrokenPipeError:
                    pass
            finally:
                connection.close()

        def do_GET(self):
            """Forwards a GET."""
            self.forward("GET")

        def do_POST(self):
            """Forwards a POST."""
            self.forward("POST")

        def log_message(self, *_):
            """Keeps the requests out of the output."""

    return Proxy


def use_the_page(host, cookie):
    """Opens the admin's page on HOST signed in with COOKIE, a Cookie header,
    and uses the Software module and the ROM group as the module's docstring says.

    The browser reaches HOST through a proxy on the loopback address that this
    process runs, because macOS gives the WebKit build no access to the local
    network while Python has it; the proxy stops with the browser."""
    server = ThreadingHTTPServer((LOOPBACK, 0), proxy_to(host))
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        browse(host, cookie, "http://%s:%d" % (LOOPBACK, server.server_address[1]))
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=PROXY_SECONDS)


def browse(host, cookie, address):
    """Uses the page of HOST's admin at ADDRESS, the proxy, signed in with COOKIE."""
    with sync_playwright() as playwright:
        browser = playwright.webkit.launch(headless=True)
        try:
            context = browser.new_context(viewport=WINDOW)
            context.add_cookies([browser_cookie(cookie, LOOPBACK)])
            page = context.new_page()
            page.goto(address + PAGE_PATH)
            page.wait_for_load_state("networkidle")
            page.evaluate(CLOSE_GREETING)

            page.evaluate(OPEN_WINDOW, "preferences")
            page.wait_for_function(SOFTWARE_OFFERED, arg=SOFTWARE_CELL, timeout=WAIT_MS)
            page.click(SOFTWARE_CELL)
            page.wait_for_function(SOFTWARE_PAGE_SHOWN, timeout=WAIT_MS)
            page.wait_for_function(SOFTWARE_LISTED, timeout=WAIT_MS)
            print("%s Preferences: Software module shown, %d catalog entries listed"
                  % (host, page.evaluate(SOFTWARE_ROWS)))

            page.evaluate(OPEN_WINDOW, "files")
            page.dblclick(VIEWER_THING % APPS_FOLDER)
            page.dblclick(VIEWER_THING % EDITOR_APP, timeout=WAIT_MS)
            page.wait_for_function(ROM_GROUP_FILLED, timeout=WAIT_MS)
            print("%s Config Editor: ROM group shown with %s" % (host, page.evaluate(ROM_GROUP_TEXT)))
            context.close()
        finally:
            browser.close()


def main(arguments):
    """Runs the checks on the HOST ARGUMENTS name for the session its --who names."""
    arguments, who = testloop.take_who(arguments)
    if len(arguments) != 1:
        sys.exit(__doc__)
    host = arguments[0]
    testloop.require_lease(host, who)
    testloop.LEASES[host] = who
    check_capabilities(host)
    cookie = testloop.another_session(host)
    try:
        use_the_page(host, cookie)
    finally:
        testloop.sign_out(host, cookie)


if __name__ == "__main__":
    main(sys.argv[1:])

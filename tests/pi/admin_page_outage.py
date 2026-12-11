#!/usr/bin/env python3
"""Watches a Pi's web admin in headless WebKit through a dropped link, with no restart.

    admin_page_outage.py HOST --who NAME

HOST is one of the test Pis (tests/pi/pilock.py), and NAME the session that
holds its lease, as pilock.py run gives it:

    pilock.py run --who NAME --host next4 -- \
        admin/.venv/bin/python3 tests/pi/admin_page_outage.py next4 --who NAME

The browser reaches the admin through a TCP relay on 127.0.0.1 (`Relay`).
For OUTAGE_SECONDS the relay forwards nothing and holds every connection
open, as a dropped link does. At its end it forgets every connection on the
Pi's side, as the Pi's TCP does once its retransmissions run out. The
browser's side of each stays open and hears nothing, which is what a browser
finds after a sleep of the computer or a Wi-Fi drop, and the relay answers
bytes the browser sends on one with a reset, as the Pi answers a connection
it forgot. New connections reach the Pi again.

The script signs in over the API with the test admin password
(`testloop.another_session()`), hands that session's cookie to the browser,
opens the Activity window and the Terminal, logs in at the Terminal as
TERMINAL_LOGIN, and drops the link. Afterwards it presses a key in the
Terminal and watches the page for AFTER_SECONDS. It exits 0 when the Info
window says the NeXT runs again, the Activity window reads on, and the
Terminal says its session ended at a new login prompt, and 1 with what it saw
otherwise. The Pi is not restarted and nothing on it is changed.

Playwright with its WebKit build is needed besides Python's standard library,
as for tests/pi/admin_page_restart.py, so it runs under `admin/.venv/bin/python3`.
"""

import asyncio
import json
import sys
import threading
import time

from playwright.sync_api import sync_playwright
from admin_page_restart import (ACTIVITY_READINGS, CLOSE_GREETING, LOCALE, OPEN_WINDOW, PAGE_PATH, WINDOW,
                                fingerprint, note)
import testloop

#: The port of the relay on 127.0.0.1, which the browser takes for the admin's.
RELAY_PORT = 18810

#: How long the link stays dropped, in seconds: longer than every time limit
#: the page reads with, so every request that went out into it has given up.
OUTAGE_SECONDS = 40

#: How long the page is watched once the link is back, in seconds.
AFTER_SECONDS = 30

#: How long the page is watched before the link drops, in seconds.
BEFORE_SECONDS = 10

#: How often the page is read while it is watched, in milliseconds.
READ_EVERY_MS = 500

#: How long a window may take to show what it was asked for, in milliseconds.
SETTLE_MS = 5000

#: The NeXT's login the Terminal opens a session for: NeXTSTEP's own `me`,
#: which has no password.
TERMINAL_LOGIN = "me"

#: What the Terminal types after the link is back, so the session that the
#: Pi forgot is noticed.
AFTER_KEYS = "ls"

#: What the Terminal says where its session ended, in the page's English
#: catalog (`terminal.ended`).
SESSION_ENDED = "[the session has ended]"

#: What the Info window says of a NeXT that runs, in the page's English catalog
#: (`state.running`), up to the time it names.
RUNNING = "running for"

#: How much one read of a socket takes at most, in bytes.
CHUNK_BYTES = 65536

#: How often a connection waiting on the link looks again, in seconds.
LOOK_EVERY_SECONDS = 0.2

#: The end of the Terminal's text the script reads, in characters.
TERMINAL_TAIL = 200

#: What the page shows that this script follows: the Activity window's text,
#: the Info window's state and the end of the Terminal's text.
PAGE_STATE = """(tail) => ({
  activity: document.querySelector('nx-window[name=activity]')?.textContent ?? '',
  info: document.getElementById('info-state')?.textContent.trim() ?? '',
  terminal: document.querySelector('nx-window[name=terminal] .xterm-rows')?.textContent.slice(-tail) ?? '',
})"""


class Relay:
    """A TCP relay from 127.0.0.1:RELAY_PORT to the admin whose link can be dropped.

    Each connection belongs to the link it was opened on, counted in `link`. A
    connection of an earlier link forwards nothing any more."""

    def __init__(self, address, port):
        """Relays to ADDRESS:PORT, with the link up."""
        self.address = address
        self.port = port
        #: Whether the link is dropped; False at the start.
        self.down = False
        #: Which link is up, counted from 0; a connection opened on an earlier one is forgotten.
        self.link = 0

    def drop(self):
        """Drops the link: nothing is forwarded until `restore()`."""
        self.down = True

    def restore(self):
        """Brings the link back as a new one, so every connection of the old one is forgotten."""
        self.link += 1
        self.down = False

    async def pipe(self, reader, writer, link, resets=None):
        """Forwards what READER says to WRITER while LINK is up and not dropped.

        Where RESETS is the browser's side, a byte it sends on a forgotten link
        resets that side, as the Pi resets a connection it forgot."""
        try:
            while data := await reader.read(CHUNK_BYTES):
                if self.link != link and resets is not None:
                    resets.transport.abort()
                    return
                if self.down or self.link != link:
                    continue
                writer.write(data)
                await writer.drain()
        except (ConnectionError, OSError):
            pass

    async def connect(self, browser_reader, browser_writer):
        """Relays one connection of the browser's, which waits while the link is dropped."""
        while self.down:
            await asyncio.sleep(LOOK_EVERY_SECONDS)
        link = self.link
        pi_reader, pi_writer = await asyncio.open_connection(self.address, self.port)
        out = asyncio.create_task(self.pipe(browser_reader, pi_writer, link, browser_writer))
        back = asyncio.create_task(self.pipe(pi_reader, browser_writer, link))
        while self.link == link and not (out.done() or back.done()):
            await asyncio.sleep(LOOK_EVERY_SECONDS)
        pi_writer.close()
        if self.link == link:
            # Either side ended it, such as the admin closing a connection
            # that stayed silent for its idle time, and the other hears so.
            browser_writer.close()
            return
        await out

    def serve(self):
        """Serves in a thread of its own for as long as the script runs."""
        async def serving():
            server = await asyncio.start_server(self.connect, "127.0.0.1", RELAY_PORT)
            async with server:
                await server.serve_forever()
        threading.Thread(target=lambda: asyncio.run(serving()), daemon=True).start()


def watch(page, seconds):
    """Reads PAGE every READ_EVERY_MS for SECONDS.

    @returns dict with the number of different Activity readings seen
      (`readings`) and the Info window's state at the end (`info`)."""
    readings = set()
    state = {}
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        page.wait_for_timeout(READ_EVERY_MS)
        state = page.evaluate(PAGE_STATE, TERMINAL_TAIL)
        readings.add(fingerprint(state["activity"]))
    return {"readings": len(readings), "info": state.get("info", "")}


def type_line(page, line):
    """Types LINE and Return into the window in front of PAGE."""
    page.keyboard.type(line)
    page.keyboard.press("Enter")


def run(host):
    """Watches the page of HOST through a dropped link.

    @returns bool, whether every check held."""
    address, port = testloop.answering_address(host)
    relay = Relay(address, port)
    relay.serve()
    cookie = testloop.another_session(host)
    base = "http://127.0.0.1:%d" % RELAY_PORT
    try:
        with sync_playwright() as playwright:
            browser = playwright.webkit.launch(headless=True)
            try:
                context = browser.new_context(viewport=WINDOW, locale=LOCALE)
                name, value = cookie.split(";", 1)[0].split("=", 1)
                context.add_cookies([{"name": name, "value": value, "url": base + PAGE_PATH}])
                page = context.new_page()
                page.goto(base + PAGE_PATH)
                page.wait_for_load_state("load")
                page.evaluate(CLOSE_GREETING)
                page.evaluate(OPEN_WINDOW, "activity")
                page.evaluate(OPEN_WINDOW, "terminal")
                page.wait_for_timeout(SETTLE_MS)
                type_line(page, TERMINAL_LOGIN)
                page.wait_for_timeout(SETTLE_MS)
                before = watch(page, BEFORE_SECONDS)
                note("before: %s" % before)
                relay.drop()
                note("the link drops")
                during = watch(page, OUTAGE_SECONDS)
                note("during: %s" % during)
                relay.restore()
                note("the link is back")
                type_line(page, AFTER_KEYS)
                after = watch(page, AFTER_SECONDS)
                terminal = page.evaluate(PAGE_STATE, TERMINAL_TAIL)["terminal"]
                note("after: %s" % after)
            finally:
                browser.close()
    finally:
        testloop.sign_out(host, cookie)
    passed = after["readings"] >= ACTIVITY_READINGS and after["info"].startswith(RUNNING) \
        and SESSION_ENDED in terminal
    print(json.dumps({"host": host, "held": passed, "before": before, "during": during, "after": after,
                      "terminal": terminal}))
    return passed


def main(arguments):
    """Runs the check for the HOST ARGUMENTS name, for the session its --who names."""
    arguments, who = testloop.take_who(arguments)
    if len(arguments) != 1:
        sys.exit(__doc__)
    host = arguments[0]
    testloop.require_lease(host, who)
    testloop.LEASES[host] = who
    sys.exit(0 if run(host) else 1)


if __name__ == "__main__":
    main(sys.argv[1:])

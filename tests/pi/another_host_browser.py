#!/usr/bin/env python3
"""Checks request.another-host in headless WebKit against next4.

A loopback-only proxy forwards to next4 with a trailing dot in the Host header.
The name resolves to the same Pi but is not its configured name, so every API
request is refused before an action. The proxy stops after the test.
"""

import http.client
import json
import threading
import urllib.error
import urllib.request

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from playwright.sync_api import sync_playwright
import testloop

HOST = "next4.fritz.box"
# The Pi's admin as a browser names it in Host and Origin: HOST and the
# admin's port (testloop.DEFAULT_ADMIN_PORT).
ADMIN_HOST = "%s:%d" % (HOST, testloop.DEFAULT_ADMIN_PORT)
# The same Pi under a name that is not its own: HOST with a trailing dot.
WRONG_HOST = "%s.:%d" % (HOST, testloop.DEFAULT_ADMIN_PORT)
EXPECTED = ("This machine does not answer to the name this page was opened under. "
            "Open it under the machine's own name or address.")


class Proxy(BaseHTTPRequestHandler):
    def forward(self, method):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length) if length else None
        wrong_host = (self.path.startswith("/api/")
                      and not self.path.startswith("/api/status")
                      and not self.path.startswith("/api/session"))
        headers = {"Host": WRONG_HOST if wrong_host else ADMIN_HOST}
        for name in ("Cookie", "Content-Type", "Origin"):
            value = self.headers.get(name)
            if value is not None:
                headers[name] = value
        connection = http.client.HTTPConnection(HOST, testloop.DEFAULT_ADMIN_PORT, timeout=20)
        try:
            connection.request(method, self.path, body=body, headers=headers)
            answer = connection.getresponse()
            data = answer.read()
            self.send_response(answer.status)
            self.send_header("Content-Type", answer.getheader("Content-Type") or "application/json")
            if answer.getheader("Set-Cookie"):
                self.send_header("Set-Cookie", answer.getheader("Set-Cookie"))
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            try:
                self.wfile.write(data)
            except BrokenPipeError:
                pass
        finally:
            connection.close()

    def do_GET(self):
        self.forward("GET")

    def do_POST(self):
        self.forward("POST")

    def log_message(self, *_):
        pass


def main():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Proxy)
    address = "http://127.0.0.1:%d" % server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        try:
            urllib.request.urlopen(address + "/api/activity", timeout=5)
        except urllib.error.HTTPError as error:
            assert error.code == 421, error.code
            assert error.read() == b'{"ok":false,"reason":"request.another-host"}'
        else:
            raise AssertionError("the proxy did not return the Pi's 421")

        password = testloop.admin_password()
        request = urllib.request.Request(
            address + "/api/session",
            data=json.dumps({"password": password}).encode("utf-8"),
            headers={"Content-Type": "application/json", "Origin": "http://" + ADMIN_HOST},
            method="POST")
        with urllib.request.urlopen(request, timeout=10) as response:
            cookie = response.headers.get("Set-Cookie").split(";", 1)[0]
            cookie_name, cookie_value = cookie.split("=", 1)

        with sync_playwright() as playwright:
            browser = playwright.webkit.launch(headless=True)
            context = browser.new_context(viewport={"width": 1700, "height": 1150})
            context.add_cookies([
                {"name": cookie_name, "value": cookie_value, "domain": "127.0.0.1", "path": "/"},
            ])
            page = context.new_page()
            page.goto(address)
            page.evaluate(
                "document.querySelector('nx-ask').close?.(true)")
            page.wait_for_timeout(1000)
            page.evaluate("document.querySelector('nx-window[name=pi]').open()")
            page.wait_for_function("document.getElementById('pi-reboot').disabled === false")
            page.evaluate("document.getElementById('pi-reboot').click()")
            page.evaluate("document.querySelector('#ask [data-answer=yes]').focus()")
            page.keyboard.press("Space")
            page.wait_for_function(
                "document.getElementById('pi-note').textContent.includes(%s)" % repr(EXPECTED))
            browser.close()
        print("request.another-host is shown in headless WebKit")
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Tests client_test.py's own waits against a stand-in admin on 127.0.0.1."""

import http.server
import json
import os
import sys
import threading
import time
import unittest
import unittest.mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import client_test  # noqa: E402 (found through the path above)

# How long every answer but a stop's and a restart's may take in a test, in seconds: `0.2`.
QUICK_SOCKET_SECONDS = 0.2
# How long a stop's and a restart's answer may take in a test, in seconds: `2`, many of QUICK_SOCKET_SECONDS.
QUICK_KIOSK_JOB_SECONDS = 2.0
# How long the stand-in admin takes to answer a stop and a restart, in seconds: `0.5`, longer than
# QUICK_SOCKET_SECONDS and shorter than QUICK_KIOSK_JOB_SECONDS, as a Pi's admin answers once NeXTSTEP has shut down.
SHUTDOWN_SECONDS = 0.5
# How often the stand-in admin's server looks for a request to stop it, in seconds: `0.05`.
SERVER_POLL_SECONDS = 0.05
# The session the case sends, which the stand-in admin does not check.
SESSION = "a session"
# What the stand-in admin answers each route of the case with, by method and path: a status and a body.
ANSWERS = {
    ("POST", "/api/kiosk/stop"): (200, {"ok": True, "reason": "guest.shut-itself-down", "running": False,
                                        "held": True, "uptime_seconds": None}),
    ("GET", "/api/screen"): (503, {"ok": False, "reason": "screen.not-running"}),
    ("POST", "/api/kiosk/start"): (200, {"ok": True, "reason": "emulator.on-its-way-back", "held": False}),
    ("POST", "/api/kiosk/restart"): (200, {"ok": True, "reason": "emulator.on-its-way-back"}),
}
# The routes whose answer the stand-in admin gives only after SHUTDOWN_SECONDS.
SHUTTING_DOWN = (("POST", "/api/kiosk/stop"), ("POST", "/api/kiosk/restart"))


class SlowStopAdmin:
    """An admin on 127.0.0.1 that answers the routes of the case about stopping the NeXT (ANSWERS) and gives the
    answers of SHUTTING_DOWN only after SHUTDOWN_SECONDS. ASKED lists the (method, path) it was asked, in order."""

    def __init__(self):
        self.asked = []
        admin = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def handle_any(self):
                asked = (self.command, self.path)
                admin.asked.append(asked)
                if asked in SHUTTING_DOWN:
                    time.sleep(SHUTDOWN_SECONDS)  # the stand-in's shutdown, which the case has to outwait
                status, body = ANSWERS[asked]
                sent = json.dumps(body).encode("utf-8")
                self.send_response(status)
                self.send_header("Content-Length", str(len(sent)))
                self.end_headers()
                self.wfile.write(sent)

            do_GET = handle_any  # noqa: N815 (BaseHTTPRequestHandler's name)
            do_POST = handle_any  # noqa: N815

            def log_message(self, *arguments):
                pass

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.base = "http://127.0.0.1:%d" % self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever,
                                       kwargs={"poll_interval": SERVER_POLL_SECONDS}, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exception):
        self.httpd.shutdown()
        self.httpd.server_close()


class KioskWaitTest(unittest.TestCase):
    """A stop and a restart are answered once NeXTSTEP has shut down, so the case waits KIOSK_JOB_SECONDS for them and
    SOCKET_SECONDS for every other answer."""

    def setUp(self):
        for name, value in (("SOCKET_SECONDS", QUICK_SOCKET_SECONDS), ("KIOSK_JOB_SECONDS", QUICK_KIOSK_JOB_SECONDS)):
            patched = unittest.mock.patch.object(client_test, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def test_a_stop_and_a_restart_that_take_longer_than_any_other_answer_are_waited_for(self):
        with SlowStopAdmin() as admin:
            machine = client_test.Machine(admin.base)
            machine.session = SESSION
            client_test.case_stopping_starting_and_restarting_the_next(machine)
            self.assertEqual(admin.asked, list(ANSWERS))

    def test_any_other_answer_that_takes_as_long_runs_out(self):
        with SlowStopAdmin() as admin:
            machine = client_test.Machine(admin.base)
            with self.assertRaises(TimeoutError):
                machine.call("POST", "/api/kiosk/stop", session=SESSION)


if __name__ == "__main__":
    unittest.main()

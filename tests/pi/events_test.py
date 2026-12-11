#!/usr/bin/env python3
"""Tests tests/pi/events.py on the host: reading a recorded stream of the
admin's events, waiting for a state with a stand-in for the stream, and
opening, reading and ending a stream from a stand-in admin on 127.0.0.1.

    python3 tests/pi/events_test.py
"""

import contextlib
import http.server
import io
import json
import os
import re
import threading
import time
import unittest
import unittest.mock

import events
import testloop

# A stream as the admin sends it (http::WriteEventRetry() and
# http::WriteEvent()): the wait before a reconnect, then two state events,
# the first with a display on HDMI1, the Workspace shown, no Control Board and
# without a NeXTdimension, and the second without a display, with the NeXT
# switched off, the Control Board shown and a halted i860 that has taken faults.
RECORDED_STREAM = (
    b"retry: 2000\n\n"
    b'event: state\ndata: {"kernel":{"commit":"abc1234","test_build":true,"boot":"00112233445566778899aabbccddeeff",'
    b'"hdmi_displays":[1],"picture":{"port":1,"width":1024,"height":600}},'
    b'"previous":{"running":true,"ready":true,"starts":3,"pending_requests":false,"dialog":"none","screen":"workspace"},'
    b'"dimension":null,"menu":false}\n\n'
    b'event: state\ndata: {"kernel":{"commit":"abc1234","test_build":true,"boot":"00112233445566778899aabbccddeeff",'
    b'"hdmi_displays":[],"picture":null},'
    b'"previous":{"running":false,"ready":true,"starts":3,"pending_requests":false,"dialog":"switched_off",'
    b'"screen":"other"},'
    b'"dimension":{"halted":true,"faults":{"unknown_instruction":0,"trap_instruction":5,"overflow":0,"instruction_access":0,'
    b'"data_access":2,"floating_point":0},"last_fault":{"kind":"data_access","address":4160753664}},"menu":true}\n\n'
)
# The state of the first recorded event, read into Python's values.
FIRST_STATE = {"kernel": {"commit": "abc1234", "test_build": True, "boot": "00112233445566778899aabbccddeeff",
                          "hdmi_displays": [1], "picture": {"port": 1, "width": 1024, "height": 600}},
               "previous": {"running": True, "ready": True, "starts": 3, "pending_requests": False, "dialog": "none",
                            "screen": "workspace"},
               "dimension": None, "menu": False}
# The line events.py prints for it after the time and the host.
FIRST_LINE = ("state running=true dialog=none screen=workspace starts=3 commit=abc1234 boot=00112233445566778899aabbccddeeff "
              "hdmi_displays=[1] picture=HDMI1:1024x600 menu=false dimension=null")
# What the line for the second names its i860 with.
SECOND_DIMENSION = "i860_halted=true i860_faults=trap_instruction:5,data_access:2 i860_last=data_access@0xf8001000"
# The dimension member of an i860 that runs and has taken no fault.
QUIET_BOARD = {"halted": False, "last_fault": None,
               "faults": {"unknown_instruction": 0, "trap_instruction": 0, "overflow": 0, "instruction_access": 0,
                          "data_access": 0, "floating_point": 0}}
# The session cookie the stand-in admin hands out, and one it has forgotten.
FRESH_COOKIE = "previously_session=fresh"
STALE_COOKIE = "previously_session=stale"
# The password the stand-in admin is signed in with.
TEST_PASSWORD = "the test password"
# How long a test waits for a state from a stream that sends none, in
# seconds: `0.3`, short, since the wait itself is what is tested.
SHORT_WAIT_SECONDS = 0.3
# How long the stand-in admin holds a silent stream open at most, in
# seconds: `5`, far past SHORT_WAIT_SECONDS.
SILENT_HOLD_SECONDS = 5
# What a printed line starts with: the local time, as events.TIME_FORMAT
# writes it.
TIME_PATTERN = r"\d\d:\d\d:\d\d "


def lines_of(stream):
    """STREAM, bytes, as the lines a connection gives, each with its end."""
    return io.BytesIO(stream).readlines()


class ParseEventsTest(unittest.TestCase):
    """parse_events() reads Server-Sent Events as a browser does."""

    def test_reads_the_admins_stream(self):
        parsed = list(events.parse_events(lines_of(RECORDED_STREAM)))
        self.assertEqual([kind for kind, _ in parsed], ["state", "state"])
        self.assertEqual(json.loads(parsed[0][1]), FIRST_STATE)
        self.assertIn('"dialog":"switched_off"', parsed[1][1])

    def test_leaves_out_comments_retry_id_and_unknown_fields(self):
        stream = b": a comment\nretry: 100\nid: 7\ncolor: blue\nevent: state\ndata: {}\n\n"
        self.assertEqual(list(events.parse_events(lines_of(stream))), [("state", "{}")])

    def test_reads_lines_that_end_in_crlf(self):
        self.assertEqual(list(events.parse_events(lines_of(b"event: state\r\ndata: {}\r\n\r\n"))), [("state", "{}")])

    def test_joins_several_data_lines(self):
        self.assertEqual(list(events.parse_events(lines_of(b"data: one\ndata: two\n\n"))), [("message", "one\ntwo")])

    def test_drops_only_the_one_space_after_the_colon(self):
        self.assertEqual(list(events.parse_events(lines_of(b"event:state\ndata:  two spaces\n\n"))), [("state", " two spaces")])

    def test_sends_no_event_without_data(self):
        self.assertEqual(list(events.parse_events(lines_of(b"event: state\n\nevent: state\ndata\n\n"))), [("state", "")])

    def test_drops_an_event_the_stream_ends_in(self):
        self.assertEqual(list(events.parse_events(lines_of(b"event: state\ndata: {}\n\nevent: state\ndata: {}\n"))), [("state", "{}")])


class DescribeTest(unittest.TestCase):
    """describe() writes one line per event."""

    def test_names_what_a_state_says(self):
        self.assertEqual(events.describe("state", FIRST_STATE), FIRST_LINE)

    def test_writes_a_member_that_is_missing_as_null(self):
        self.assertEqual(events.describe("state", {}),
                         "state running=null dialog=null screen=null starts=null commit=null boot=null hdmi_displays=null "
                         "picture=null menu=null dimension=null")

    def test_says_whether_the_menu_shows(self):
        self.assertIn(" menu=true ", events.describe("state", {events.MENU_MEMBER: True}))
        self.assertIn(" menu=false ", events.describe("state", {events.MENU_MEMBER: False}))

    def test_writes_the_hdmi_ports_as_one_word(self):
        self.assertIn(" hdmi_displays=[0,1] ", events.describe("state", {"kernel": {"hdmi_displays": [0, 1]}}))
        self.assertIn(" hdmi_displays=[] ", events.describe("state", {"kernel": {"hdmi_displays": []}}))

    def test_names_the_pictures_port_and_size(self):
        firmware = {"kernel": {"picture": {"port": None, "width": 1920, "height": 1080}}}
        self.assertIn(" picture=firmware:1920x1080 ", events.describe("state", firmware))
        self.assertIn(" picture=null ", events.describe("state", {"kernel": {"picture": None}}))

    def test_names_the_second_displays_port(self):
        shown = {"kernel": {"picture": {"port": 1, "width": 1024, "height": 768, "second": 0}}}
        self.assertIn(" picture=HDMI1:1024x768,second=HDMI0 ", events.describe("state", shown))
        nowhere = {"kernel": {"picture": {"port": 1, "width": 1024, "height": 768, "second": None}}}
        self.assertIn(" picture=HDMI1:1024x768,second=none ", events.describe("state", nowhere))

    def test_names_an_i860_without_a_fault(self):
        self.assertTrue(events.describe("state", {"dimension": QUIET_BOARD}).endswith(" i860_halted=false i860_faults=none i860_last=none"))

    def test_writes_another_kind_as_json(self):
        self.assertEqual(events.describe("other", {"a": 1}), 'other {"a":1}')


class WaitForStateTest(unittest.TestCase):
    """wait_for_state() returns the first state that fits, and fails when none comes."""

    def stand_in(self, sent, then=None):
        """A source of events that yields SENT, then raises THEN, if given, and
        records the deadline it was given in self.deadlines."""
        self.deadlines = []

        def source(host, deadline):
            self.deadlines.append(deadline)
            yield from sent
            if then is not None:
                raise then

        return source

    def test_returns_the_first_state_that_fits(self):
        source = self.stand_in([("other", {}), ("state", {"n": 1}), ("state", {"n": 2}), ("state", {"n": 3})])
        before = time.monotonic()
        self.assertEqual(events.wait_for_state("next5", lambda state: state["n"] >= 2, 30, source), {"n": 2})
        self.assertGreaterEqual(self.deadlines[0], before + 30)

    def test_fails_when_the_stream_ends_first(self):
        source = self.stand_in([("state", {"n": 1})])
        with self.assertRaisesRegex(testloop.TestLoopError, "ended before"):
            events.wait_for_state("next5", lambda state: state["n"] == 2, 30, source)

    def test_fails_when_no_state_fits_in_time(self):
        source = self.stand_in([("state", {"n": 1})], events.EventsTimedOut("no event came before the deadline"))
        with self.assertRaisesRegex(testloop.TestLoopError, "within 30 s"):
            events.wait_for_state("next5", lambda state: state["n"] == 2, 30, source)


class StandInAdmin(http.server.BaseHTTPRequestHandler):
    """An admin with one session and one stream: RECORDED_STREAM, or a stream
    that stays silent until the test lets it go."""

    # Whether the stream stays silent; the test sets it.
    silent = False
    # Set by the test to let a silent stream end.
    released = threading.Event()

    def log_message(self, format, *args):
        """Keeps the test's output to its results."""

    def do_POST(self):
        """Signs the browser in: any password, the session FRESH_COOKIE."""
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.send_response(200)
        self.send_header("Set-Cookie", FRESH_COOKIE + "; Path=/; HttpOnly")
        self.send_header("Content-Length", "2")
        self.end_headers()
        self.wfile.write(b"{}")

    def do_GET(self):
        """Opens the stream for the session FRESH_COOKIE, and refuses any
        other as the admin refuses a session it has forgotten."""
        if self.headers.get("Cookie") != FRESH_COOKIE:
            body = json.dumps({"ok": False, "reason": testloop.REASON_PASSWORD_REQUIRED}).encode("utf-8")
            self.send_response(403)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        self.send_response(200)
        self.send_header("Content-Type", events.STREAM_TYPE)
        self.send_header("Connection", "close")
        self.end_headers()
        if self.silent:
            self.wfile.write(b"retry: 2000\n\n")
            self.wfile.flush()
            self.released.wait(SILENT_HOLD_SECONDS)
            return
        self.wfile.write(RECORDED_STREAM)


class StreamTest(unittest.TestCase):
    """events() and main() against a stand-in admin on 127.0.0.1."""

    def setUp(self):
        StandInAdmin.silent = False
        StandInAdmin.released = threading.Event()
        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), StandInAdmin)
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        self.host = "127.0.0.1:%d" % self.httpd.server_address[1]
        testloop.SESSIONS[self.host] = STALE_COOKIE
        self.environment = unittest.mock.patch.dict(os.environ, {testloop.PASSWORD_VARIABLE: TEST_PASSWORD})
        self.environment.start()

    def tearDown(self):
        StandInAdmin.released.set()
        self.environment.stop()
        self.httpd.shutdown()
        self.httpd.server_close()
        testloop.SESSIONS.pop(self.host, None)
        testloop.ANSWERING.pop(self.host, None)

    def test_reads_every_event_after_signing_in_again(self):
        received = list(events.events(self.host))
        self.assertEqual([kind for kind, _ in received], ["state", "state"])
        self.assertEqual(received[0][1], FIRST_STATE)
        self.assertEqual(testloop.SESSIONS[self.host], FRESH_COOKIE)

    def test_wait_for_state_reads_the_stream(self):
        state = events.wait_for_state(self.host, lambda state: state["previous"]["dialog"] == "switched_off", 30)
        self.assertFalse(state["previous"]["running"])

    def test_a_silent_stream_times_out(self):
        StandInAdmin.silent = True
        started = time.monotonic()
        with self.assertRaisesRegex(testloop.TestLoopError, "within"):
            events.wait_for_state(self.host, lambda state: True, SHORT_WAIT_SECONDS)
        self.assertLess(time.monotonic() - started, SILENT_HOLD_SECONDS)

    def test_main_prints_each_event_and_the_end(self):
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            code = events.main([self.host])
        lines = printed.getvalue().splitlines()
        self.assertEqual(code, testloop.EXIT_FAILED)
        self.assertEqual(len(lines), 3)
        self.assertRegex(lines[0], "^" + TIME_PATTERN + re.escape(self.host + " " + FIRST_LINE) + "$")
        self.assertIn("running=false dialog=switched_off screen=other", lines[1])
        self.assertIn(" hdmi_displays=[] picture=null menu=true ", lines[1])
        self.assertTrue(lines[1].endswith(" " + SECOND_DIMENSION))
        self.assertRegex(lines[2], "^" + TIME_PATTERN + re.escape(self.host + " ended: " + events.ENDED_BY_THE_PI) + "$")

    def test_main_says_why_a_stream_did_not_open(self):
        self.httpd.shutdown()
        self.httpd.server_close()
        testloop.ANSWERING.pop(self.host, None)
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            code = events.main([self.host])
        self.assertEqual(code, testloop.EXIT_FAILED)
        self.assertRegex(printed.getvalue(), "^" + TIME_PATTERN + re.escape(self.host) + " ended: .+\n$")

    def test_main_prints_the_usage_without_a_host(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(events.main([]), testloop.EXIT_USAGE)


if __name__ == "__main__":
    unittest.main()

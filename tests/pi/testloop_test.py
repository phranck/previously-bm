#!/usr/bin/env python3
"""Tests of testloop.py's requests and shutdown on a slow emulator, of the
address it reaches a Pi at when the Pi's name also resolves to an old one, of
the session the admin asks for and the password it signs in with, from a
variable, a file it names or the test Pis' own file, of a Pi with the fleet
user's password, which claim takes over, of the kernel sent whole
in one request, of a kernel
built from uncommitted changes or named for another Pi, which is never
deployed, of the line a deploy without a shutdown prints only where NeXTSTEP
is not shut down cleanly, of a native Previous action, of its power
key, which is never pressed on a NeXT that is off or starting, of an open Cockpit
closed before the power key, of a NeXT that switches itself off while the
Pi's log file starts anew, of a restart that comes without a reply to the
reboot request, of restart() alone, which sends no kernel, of the log's text
from the last start on, from the current log or the older one, of the older log
the admin serves or does not have, of the card's config.txt read and replaced, of the lease of tests/pi/pilock.py that every command
reaching a Pi, status aside, needs before it sends anything, of the names
the other scripts take from testloop, which have to be defined in it, and of
the keys' usages and the Cockpit's entries testloop names, which have to be
the kernel's, of a key pressed with Shift held, which lets Shift go also
where the key fails, and of the run's screenshot, which goes into build/ of
the tree wherever the run starts and makes build/ where it is missing.

    python3 tests/pi/testloop_test.py

An admin that answers late or resets connections is played by a local HTTP
server; the Power panel by stand-ins for the key presses, the screen and the
status. The waits are shortened so the tests take a second or two.
"""

import ast
import contextlib
import http.server
import io
import json
import os
import re
import shlex
import shutil
import socket
import socketserver
import tempfile
import threading
import time
import unittest
import unittest.mock

import pilock
import testloop

# Shortened waits, so a test that waits for a deadline is quick.
QUICK_PAUSE_SECONDS = 0.01
QUICK_RETRY_SECONDS = 2.0
QUICK_GIVE_UP_SECONDS = 0.3
QUICK_PANEL_WAIT_SECONDS = 0.5
QUICK_KEY_REPEAT_SECONDS = 0.1
# How long claim_code() waits for a code in a test, in seconds: `0.2`, many of QUICK_PAUSE_SECONDS.
QUICK_CLAIM_CODE_WAIT_SECONDS = 0.2
QUICK_SHUTDOWN_WAIT_SECONDS = 0.5
# A deadline is missed by at most this much: the longest pause plus slack.
LATE_SECONDS = 1.0
# How often a stand-in server looks whether it is to stop, in seconds: `0.01`. Its shutdown() waits for that look, so
# socketserver's own interval of 0.5 s would add up to half a second to each test that starts a server.
SERVER_POLL_SECONDS = 0.01
# More resets than a handful of retries outlasts: only retrying until the
# deadline gets through them.
MANY_RESETS = 6
# An admin that never answers.
ALWAYS_RESETS = 10 ** 6
# An HTTP error, which is an answer, and one that says a file is not there.
FORBIDDEN = 403
NOT_FOUND = 404
# The boots a restarting Pi reports in its status: before the restart, then after it.
BOOT_BEFORE = "the boot before the restart"
BOOT_AFTER = "the boot after the restart"
# The presses of the power key before the Power panel shows.
PRESSES_UNTIL_PANEL = 3
# The password the stand-in admin accepts, and one it does not.
PASSWORD = "a test password"
WRONG_PASSWORD = "not the password"
# The name give_password() gives testloop.DEFAULT_PASSWORD_FILE in a folder of the test's own, which holds no file until
# the test writes one: `test-admin-password`.
DEFAULT_PASSWORD_NAME = "test-admin-password"
# The name Quick gives testloop.SECRETS_FILE in the folder give_password() makes, which holds no file until a test
# writes one: `secrets`. No test reads the secrets file of the machine it runs on.
SECRETS_NAME = "secrets"
# The password the fleet's user has in the tests, which the stand-in admin has where a test says a card gave it.
FLEET_PASSWORD = "the fleet user's password"
# The bytes of the kernel the tests send.
TEST_KERNEL_BYTES = 24
# The status the stand-in admin refuses with, and a reason the admin gives it
# with (kReasonSavedNameTaken in interface/admin-frame/reasons.hpp).
CONFLICT = 409
REASON_CONFLICT = "saved.name-taken"
# The Web Admin listens only on this port.
ADMIN_PORT = 8810
# The header that defines the admin's port for the kernel and the desktop
# simulator, relative to the repository's root.
WEB_ADDRESS_HEADER = os.path.join("core", "network", "web_address.hpp")
# How the header defines a port: `inline constexpr std::uint16_t NAME = PORT;`.
PORT_DEFINITION = r"inline constexpr std::uint16_t %s = (\d+);"
# The header that names the keys the kernel does something by, relative to the repository's root, and how it defines
# the one testloop names USAGE_NAME: `#define PRVSLY_USAGE_NAME 0xHEX`.
USAGES_HEADER = os.path.join("core", "input", "usages.h")
USAGE_DEFINITION = r"#define PRVSLY_%s\s+(0x[0-9A-Fa-f]+)\b"
# What the name of each of testloop's keys begins with, and the keys among them the header does not name: the letter
# A and the digit 1, which the kernel does nothing by.
USAGE_PREFIX = "USAGE_"
USAGES_OUTSIDE_THE_HEADER = ("USAGE_A", "USAGE_ONE")
# The file that maps the US keyboard's keys to characters, relative to the repository's root, how it defines the first
# letter's and the first digit's usage, `constexpr std::uint8_t NAME = 0xHEX;`, and how it defines the digits' row,
# `constexpr std::string_view kDigits = "DIGITS";`.
US_LAYOUT_SOURCE = os.path.join("core", "input", "us_layout.cpp")
LAYOUT_USAGE_DEFINITION = r"constexpr std::uint8_t %s = (0x[0-9A-Fa-f]+);"
LAYOUT_DIGITS_DEFINITION = r'constexpr std::string_view kDigits = "([0-9]+)";'
# How us_layout.cpp defines the digits' row with Shift, `constexpr std::string_view kShiftedDigits = "ROW";`, and one
# of its symbol keys, `{.plain = 'C', .shifted = 'C', .usage = 0xHEX}`, each character maybe escaped by a backslash.
LAYOUT_SHIFTED_DIGITS_DEFINITION = r'constexpr std::string_view kShiftedDigits = "([^"]+)";'
LAYOUT_SYMBOL_DEFINITION = r"\{\.plain = '(\\?.)', \.shifted = '(\\?.)', \.usage = (0x[0-9A-Fa-f]+)\}"
# The backslash C++ escapes a character literal's quote and backslash with.
ESCAPE = "\\"
# Each of testloop's first keys of a run of typed characters, by its name, with the name us_layout.cpp gives it.
LAYOUT_USAGES = (("USAGE_A", "kUsageA"), ("USAGE_ONE", "kUsageOne"))
# The letters a US keyboard types without Shift, in the order of their keys: `26`, a to z.
LETTER_KEYS = 26
# Text typed without Shift, and the usages of its keys: the first and the last letter, and the first and the last digit
# of the digits' row, whose last is 0.
TYPED_TEXT = "az10"
TYPED_USAGES = [0x04, 0x1D, 0x1E, 0x27]
# Characters that take Shift, which typing_usages() refuses.
SHIFTED_CHARACTERS = ("A", "!", "_")
# A character no key of a US keyboard types, which typed_keys() refuses.
UNTYPED_CHARACTER = "é"
# Text with a key of each kind, and its keys: a capital, a space, a character above a digit and one above a symbol
# with Shift, and a symbol and a digit without.
SHIFTED_TEXT = "Z !?-0"
SHIFTED_KEYS = [(0x1D, True), (0x2C, False), (0x1E, True), (0x38, True), (0x2D, False), (0x27, False)]
# The file that lists the Cockpit's entries, relative to the repository's root, what begins and ends its list
# kEntries, and how the list names an entry: `Entry{.label = "LABEL"`.
MENU_STRUCTURE_SOURCE = os.path.join("interface", "f12", "menu_structure.cpp")
ENTRIES_START = "constexpr std::array kEntries{"
ENTRIES_END = "};"
ENTRY_LABEL = r'Entry\{\.label = "([^"]+)"'
# Each of testloop's entries by its name, with the label the menu shows for it.
ENTRY_LABELS = (("ENTRY_INFO", "Info..."), ("ENTRY_DISKS", "Disks..."), ("ENTRY_MACHINE", "Machine..."),
                ("ENTRY_STARTUP", "Startup..."), ("ENTRY_DISPLAY", "Display..."), ("ENTRY_SOUND", "Sound..."),
                ("ENTRY_KEYBOARD_MOUSE", "Keyboard & Mouse..."),
                ("ENTRY_NETWORK", "Network..."), ("ENTRY_ADMINISTRATION", "Administration..."),
                ("ENTRY_EMMC", "eMMC-Memory..."), ("ENTRY_COOLING", "Cooling..."), ("ENTRY_RESTART_NEXT", "Restart NeXT"),
                ("ENTRY_RESTART_PREVIOUSLY", "Restart Previously"), ("ENTRY_POWER_OFF", "Power Off"), ("ENTRY_HIDE", "Hide"))
# Models /api/status names that have no fan connector although their names start like one that has: the Pi 500 and
# the CM5 Lite (ShownBoardName() in boards/raspberry-pi/kernel/shown_board_name.hpp).
MODELS_WITHOUT_FAN = ("Raspberry Pi 500", "Raspberry Pi CM5 Lite", "Raspberry Pi 4 Model B")
# The admin password the password tests give the stand-in admin in place of PASSWORD.
NEW_PASSWORD = "a new test password"
# The admin's route that installs a kernel sent as the body of one request,
# which every build has (kKernelRoute in interface/admin-kernel/kernel_routes.hpp).
KERNEL_ROUTE = "/api/kernel"
# Where a test build's admin answers the claim code its screen shows
# (interface/admin-test/test_routes.hpp), and the code the stand-in shows.
CLAIM_CODE_ROUTE = "/api/test/claim-code"
CLAIM_CODE = "12345678"
# The banners the kernels in the tests carry, as a kernel logs its first line
# (boards/raspberry-pi/kernel/pi_kernel.cpp): a committed build, a build of
# uncommitted changes, and one as run used to make it, with the time after it.
CLEAN_BANNER = "Previously 0.2.0 (abc, Previous r1858)"
DIRTY_BANNER = "Previously 0.2.0 (6de246e-dirty, Previous r1858)"
TIMED_DIRTY_BANNER = "Previously 0.2.0 (6de246e-dirty+1793721706, Previous r1858)"
# What a kernel holds around its banner in the tests.
KERNEL_PADDING = b"\x00\x7fELF kernel bytes\x00"
# The test Pi the lease tests act on, by the name pilock.py leases it under,
# and by the longer name its router gives it.
LEASED_PI = "next4"
LEASED_PI_FULL_NAME = "next4.fritz.box"
# An address, which names no test Pi pilock.py leases.
PI_ADDRESS = "192.168.178.44"
# The hosts a check reaches the Pi LEASED_PI_FULL_NAME by besides that name: a label for the address it kept
# (testloop.FIXED_ADDRESSES), and the name the Pi took.
KEPT_ADDRESS_HOST = "next4.at-its-address"
RENAMED_HOST = "imager-next4.fritz.box"
# The address a label is kept for in the tests, which no resolver gives and nothing listens at.
KEPT_ADDRESS = ("192.0.2.4", 8810)
# The session the lease tests act for, and another one that holds the Pi instead.
SESSION = "testloop-test-session"
OTHER_SESSION = "another session"
# A lease that lasts the whole test, in minutes: `10`.
LONG_LEASE_MINUTES = 10.0
# A lease that has run out already, one second ago, in minutes: `-1 / 60`.
EXPIRED_LEASE_MINUTES = -1.0 / 60.0
# How long a wait in the lease tests may take at most before it counts as one
# that went on polling, in seconds: `5`.
LEASE_WAIT_SECONDS = 5
# The answer TricklingServer never finishes: the length it announces, in
# bytes, and the pause between two of its bytes, in seconds, far below any
# read timeout.
ENDLESS_BYTES = 10 ** 9
TRICKLE_PAUSE_SECONDS = 0.05
# The most of a request TricklingServer reads before it answers, in bytes.
REQUEST_BYTES = 64 * 1024
# The shortened limits of the timeout tests, in seconds: for one answer, and
# for resolving a name.
QUICK_ANSWER_DEADLINE_SECONDS = 0.3
QUICK_RESOLVE_SECONDS = 0.3
# The seconds a request in the timeout tests gives its answer of its own:
# `0.9`, three times QUICK_ANSWER_DEADLINE_SECONDS and below HUNG_SECONDS.
OWN_ANSWER_SECONDS = 0.9
# How long a timeout test waits for a call that should have ended, in
# seconds, before it counts the call as hung: `5`.
HUNG_SECONDS = 5.0
# The characters of the log before the shutdown in the rotation test: `1000`,
# more than the file the log starts anew with holds.
LOG_BEFORE_ROTATION_CHARACTERS = 1000
# The log before that shutdown: one line of LOG_BEFORE_ROTATION_CHARACTERS
# characters.
LOG_BEFORE_ROTATION = "x" * (LOG_BEFORE_ROTATION_CHARACTERS - 1) + "\n"
# The log file the Pi starts anew once the one before it is full (LogRotation
# in core/log/log_rotation.hpp), holding only the line of the switch-off.
ROTATED_LOG = "Nov 11 07:32:08.87 prvsly: %s\n" % testloop.SWITCHED_OFF
# What deploy() prints without a shutdown where NeXTSTEP is not shut down
# cleanly.
NOT_SHUT_DOWN_LINE = "NeXTSTEP is not shut down: its next start checks the disk."
# The models the test Pis' status names (/api/status): next4's, next5's and
# next500's, as each answered on 2026-11-19, and one of a board Previously
# has no kernel for.
MODEL_PI4 = "Raspberry Pi 4 Model B"
MODEL_PI5 = "Raspberry Pi 5"
MODEL_PI500 = "Raspberry Pi 500"
MODEL_WITHOUT_KERNEL = "Raspberry Pi 3 Model B"
# A kernel's file named for no Pi, as a scratch series named one.
UNLOADED_KERNEL = "div2.img"
# The reason the admin gives a native action while an earlier request waits
# (kReasonPreviousBusy in interface/admin-utcp/system_routes.cpp).
REASON_PREVIOUS_BUSY = "previous_busy"
# A native action the tests ask for.
ACTION_ROUTE = "/api/test/restart-next"
# The folders whose scripts take names from testloop: tests/pi, and tests/desktop, whose run.py imports its keys.
IMPORTER_FOLDERS = (os.path.join(testloop.ROOT, "tests", "pi"), os.path.join(testloop.ROOT, "tests", "desktop"))
# The module those scripts import, by the name `import` gives it.
TESTLOOP_MODULE = "testloop"
# The ending of a Python script's file.
SCRIPT_SUFFIX = ".py"


def previous_state(running, dialog):
    """A structured state whose Previous runs the NeXT where RUNNING and waits
    in DIALOG, as the admin writes it."""
    return {testloop.PREVIOUS_MEMBER: {testloop.RUNNING_MEMBER: running, testloop.DIALOG_MEMBER: dialog}}


# The state of a NeXTSTEP that is up, and of a NeXT that is switched off.
NEXTSTEP_UP = previous_state(True, testloop.NO_DIALOG)
NEXT_OFF = previous_state(False, testloop.SWITCHED_OFF_DIALOG)
# A log in which NeXTSTEP switched the NeXT off, and one in which the admin
# switched it off at once after that.
CLEAN_OFF_LOG = "prvsly: speed 100%%\nprvsly: %s\n" % testloop.SWITCHED_OFF
AT_ONCE_LOG = CLEAN_OFF_LOG + "prvsly: %s\n" % testloop.SWITCHED_OFF_AT_ONCE


def write_kernel(folder, banner, name="previously-pi5.img"):
    """Writes a kernel named NAME into FOLDER whose bytes hold BANNER, and
    returns its path."""
    path = os.path.join(folder, name)
    with open(path, "wb") as kernel:
        kernel.write(KERNEL_PADDING + banner.encode("ascii") + KERNEL_PADDING)
    return path


def give_password(test, password):
    """Gives TEST, a unittest.TestCase being set up, PASSWORD as the admin password in testloop.PASSWORD_VARIABLE
    until it ends, without testloop.PASSWORD_FILE_VARIABLE, and with testloop.DEFAULT_PASSWORD_FILE named
    DEFAULT_PASSWORD_NAME in an empty folder of its own, so that no test reads the password file of the machine it runs
    on. Returns that path, where the test may write a file. The environment and the path are put back, and the folder
    removed, once TEST ends."""
    environment = unittest.mock.patch.dict(os.environ, {testloop.PASSWORD_VARIABLE: password})
    environment.start()
    test.addCleanup(environment.stop)
    os.environ.pop(testloop.PASSWORD_FILE_VARIABLE, None)
    folder = tempfile.TemporaryDirectory(prefix="testloop-test-password-")
    test.addCleanup(folder.cleanup)
    default_file = os.path.join(folder.name, DEFAULT_PASSWORD_NAME)
    patched = unittest.mock.patch.object(testloop, "DEFAULT_PASSWORD_FILE", default_file)
    patched.start()
    test.addCleanup(patched.stop)
    return default_file


class ResettingServer:
    """An admin on 127.0.0.1 that resets its first RESETS connections and
    then answers every request with STATUS and BODY."""

    def __init__(self, resets, body=b"ok", status=200):
        self.requests = 0
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802 (BaseHTTPRequestHandler's name)
                server.requests += 1
                if server.requests <= resets:
                    # Closed without an answer: the client sees the
                    # connection reset, as a Pi's that is restarting.
                    self.close_connection = True
                    self.connection.close()
                    return
                self.send_response(status)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            do_POST = do_GET  # noqa: N815

            def log_message(self, *arguments):
                pass

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.host = "127.0.0.1:%d" % self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever,
                                       kwargs={"poll_interval": SERVER_POLL_SECONDS}, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exception):
        self.httpd.shutdown()
        self.httpd.server_close()


class TricklingServer:
    """An admin on 127.0.0.1 that takes every connection and answers it with
    a body of ENDLESS_BYTES, one byte every TRICKLE_PAUSE_SECONDS, so its
    answer never ends although no single read waits long. CONNECTIONS counts
    the connections it took."""

    def __init__(self):
        self.connections = 0
        self.stopped = threading.Event()
        server = self

        class Handler(socketserver.BaseRequestHandler):
            def handle(self):
                server.connections += 1
                self.request.recv(REQUEST_BYTES)
                try:
                    self.request.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % ENDLESS_BYTES)
                    while not server.stopped.wait(TRICKLE_PAUSE_SECONDS):
                        self.request.sendall(b"x")
                except OSError:
                    return

        self.tcp = socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler)
        self.tcp.daemon_threads = True
        self.host = "127.0.0.1:%d" % self.tcp.server_address[1]
        self.thread = threading.Thread(target=self.tcp.serve_forever,
                                       kwargs={"poll_interval": SERVER_POLL_SECONDS}, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exception):
        self.stopped.set()
        self.tcp.shutdown()
        self.tcp.server_close()


def ends(test, function, *arguments):
    """What FUNCTION(ARGUMENTS) raised, None if it returned, run in a thread of
    its own; fails TEST if the call has not ended within HUNG_SECONDS."""
    raised = []

    def call():
        try:
            function(*arguments)
        except BaseException as error:  # noqa: BLE001 (the test looks at what it was)
            raised.append(error)
        else:
            raised.append(None)

    worker = threading.Thread(target=call, daemon=True)
    worker.start()
    worker.join(HUNG_SECONDS)
    test.assertFalse(worker.is_alive(), "%s still runs after %s s" % (function.__name__, HUNG_SECONDS))
    return raised[0]


class StandInAdmin:
    """An admin on 127.0.0.1 that signs in its PASSWORD, PASSWORD at first,
    wants the session it handed out on every other route, and can forget its
    sessions as a restart does. GET /api/session says whether the machine is
    claimed and whether the request's session holds. POST /api/password takes
    the claim code on a machine that is not claimed, and a session on one that
    is, whose sessions it then all ends, as the admin does; either way the
    body's password becomes PASSWORD and a new session is handed out. POST
    /api/session/end ends the request's session alone. CALLS
    lists what it was asked, as (method, path, body, Origin, Cookie). BODIES
    maps a route's path without its query to the body it answers a signed-in
    request with; every other route answers "ok". A machine that is not
    claimed answers CLAIM_CODE_ROUTE with testloop.REASON_NO_CLAIM_CODE for its
    first HIDDEN asks, as the admin does until its next look shows the code."""

    def __init__(self, claimed=True, bodies=None, hidden=0):
        self.claimed = claimed
        self.hidden = hidden
        self.password = PASSWORD
        self.bodies = bodies or {}
        self.sessions = set()
        self.calls = []
        self.issued = 0
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def answer(self, status, body, cookie=None):
                self.send_response(status)
                self.send_header("Content-Length", str(len(body)))
                if cookie:
                    self.send_header("Set-Cookie", "previously_session=%s; Path=/; HttpOnly" % cookie)
                self.end_headers()
                self.wfile.write(body)

            def refuse(self, status, reason):
                self.answer(status, json.dumps({"ok": False, "reason": reason}).encode("utf-8"))

            def open_session(self):
                server.issued += 1
                cookie = "s%d" % server.issued
                server.sessions.add(cookie)
                self.answer(200, b'{"ok":true}', cookie)

            def handle_any(self):
                length = int(self.headers.get("Content-Length", "0"))
                body = self.rfile.read(length)
                cookie = (self.headers.get("Cookie") or "").partition("=")[2]
                server.calls.append((self.command, self.path, body, self.headers.get("Origin"), cookie))
                if self.path == "/api/session" and self.command == "GET":
                    self.answer(200, json.dumps({"claimed": server.claimed,
                                                 "signed_in": cookie in server.sessions}).encode("utf-8"))
                elif self.path == "/api/session":
                    if json.loads(body).get("password") == server.password:
                        self.open_session()
                    else:
                        self.refuse(FORBIDDEN, "password.refused")
                elif self.path == CLAIM_CODE_ROUTE and not server.claimed and server.hidden:
                    server.hidden -= 1
                    self.refuse(NOT_FOUND, testloop.REASON_NO_CLAIM_CODE)
                elif self.path == testloop.SESSION_END_ROUTE:
                    server.sessions.discard(cookie)
                    self.answer(200, b'{"ok":true}')
                elif self.path == CLAIM_CODE_ROUTE and not server.claimed:
                    self.answer(200, json.dumps({"code": CLAIM_CODE}).encode("utf-8"))
                elif self.path == "/api/password":
                    if not server.claimed and json.loads(body).get("code") != CLAIM_CODE:
                        self.refuse(FORBIDDEN, "claim.code-refused")
                        return
                    if server.claimed and cookie not in server.sessions:
                        self.refuse(FORBIDDEN, "password.required")
                        return
                    server.sessions.clear()
                    server.claimed = True
                    server.password = json.loads(body).get("password")
                    self.open_session()
                elif cookie not in server.sessions:
                    self.refuse(FORBIDDEN, "password.required")
                elif self.path == "/api/conflict":
                    self.refuse(CONFLICT, REASON_CONFLICT)
                else:
                    self.answer(200, server.bodies.get(self.path.partition("?")[0], b"ok"))

            do_GET = handle_any  # noqa: N815
            do_POST = handle_any  # noqa: N815

            def log_message(self, *arguments):
                pass

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.host = "127.0.0.1:%d" % self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever,
                                       kwargs={"poll_interval": SERVER_POLL_SECONDS}, daemon=True)

    def forget(self):
        """Forgets every session, as a restart does."""
        self.sessions.clear()

    def paths(self, method):
        """The paths asked with METHOD, in order."""
        return [path for called, path, *_ in self.calls if called == method]

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exception):
        self.httpd.shutdown()
        self.httpd.server_close()


#: The body a TruncatingServer answers with once it stops cutting answers short.
TRUNCATING_BODY = b"0123456789"
#: The bytes of that body the first answer sends before the connection closes.
TRUNCATED_BYTES = 4
#: A key request as the record tests send it, and the query in it, which a record never shows.
RECORDED_QUERY = "usage=4"
RECORDED_PATH = "/api/test/key?" + RECORDED_QUERY
#: The clock of the attempt the record tests time, in seconds: its start, its head, its two pieces, its end ten seconds
#: (the admin's kWriteSeconds) after the last piece.
RECORDED_TIMES = (0.0, 1.0, 1.5, 4.5, 14.5)
#: The bytes its head promises, and the sizes of its two pieces.
RECORDED_BYTES = 65536
RECORDED_PIECES = (1000, 2000)
#: Its longest wait, three seconds after its first 1000 bytes, and the seconds from its last piece to its end.
RECORDED_LONGEST_WAIT = (3.0, 1000)
RECORDED_TAIL_SECONDS = 10.0


class TruncatingServer:
    """An admin on 127.0.0.1 whose first answer promises TRUNCATING_BODY and
    closes after TRUNCATED_BYTES of it, as a Pi does that is restarting in the
    middle of a screenshot. Its later answers are whole."""

    def __init__(self):
        self.requests = 0
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802 (BaseHTTPRequestHandler's name)
                server.requests += 1
                self.send_response(200)
                self.send_header("Content-Length", str(len(TRUNCATING_BODY)))
                self.end_headers()
                if server.requests == 1:
                    self.wfile.write(TRUNCATING_BODY[:TRUNCATED_BYTES])
                    self.wfile.flush()
                    self.close_connection = True
                    return
                self.wfile.write(TRUNCATING_BODY)

            do_POST = do_GET  # noqa: N815

            def log_message(self, *arguments):
                pass

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.host = "127.0.0.1:%d" % self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever,
                                       kwargs={"poll_interval": SERVER_POLL_SECONDS}, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exception):
        self.httpd.shutdown()
        self.httpd.server_close()


class Quick(unittest.TestCase):
    """Shortens testloop's waits for a test, gives it the admin password and
    no password file of the machine it runs on (give_password()), names a
    secrets file of its own that does not exist yet (SECRETS_NAME), and puts
    everything back after."""

    NAMES = ("RETRY_SECONDS", "RETRY_PAUSE_FIRST_SECONDS", "PANEL_WAIT_SECONDS",
             "POWER_KEY_REPEAT_SECONDS", "SHUTDOWN_WAIT_SECONDS", "key", "wait_for_screen", "shows",
             "runs", "require_test_build", "read_log", "status", "put", "shutdown",
             "request", "POLL_SECONDS", "STATUS_POLL_SECONDS", "addresses",
             "tree_commit", "RESTART_WAIT_SECONDS", "exchange", "read_older_log",
             "CLAIM_CODE_WAIT_SECONDS", "CLAIM_CODE_POLL_SECONDS", "SECRETS_FILE")

    def setUp(self):
        self.saved = {name: getattr(testloop, name) for name in self.NAMES if hasattr(testloop, name)}
        testloop.RETRY_SECONDS = QUICK_RETRY_SECONDS
        testloop.RETRY_PAUSE_FIRST_SECONDS = QUICK_PAUSE_SECONDS
        testloop.PANEL_WAIT_SECONDS = QUICK_PANEL_WAIT_SECONDS
        testloop.POWER_KEY_REPEAT_SECONDS = QUICK_KEY_REPEAT_SECONDS
        testloop.SHUTDOWN_WAIT_SECONDS = QUICK_SHUTDOWN_WAIT_SECONDS
        testloop.POLL_SECONDS = QUICK_PAUSE_SECONDS
        testloop.STATUS_POLL_SECONDS = QUICK_PAUSE_SECONDS
        testloop.CLAIM_CODE_WAIT_SECONDS = QUICK_CLAIM_CODE_WAIT_SECONDS
        testloop.CLAIM_CODE_POLL_SECONDS = QUICK_PAUSE_SECONDS
        testloop.SESSIONS.clear()
        testloop.PASSWORDS.clear()
        self.default_password_file = give_password(self, PASSWORD)
        testloop.SECRETS_FILE = os.path.join(os.path.dirname(self.default_password_file), SECRETS_NAME)

    def tearDown(self):
        testloop.SESSIONS.clear()
        testloop.PASSWORDS.clear()
        for name, value in self.saved.items():
            setattr(testloop, name, value)


class RequestTest(Quick):
    def test_a_repeatable_request_outlasts_many_resets(self):
        with ResettingServer(resets=MANY_RESETS) as server:
            self.assertEqual(testloop.exchange(server.host, "/api/test/log")[0], b"ok")
            self.assertEqual(server.requests, MANY_RESETS + 1)

    def test_a_repeatable_request_gives_up_at_its_deadline(self):
        testloop.RETRY_SECONDS = QUICK_GIVE_UP_SECONDS
        with ResettingServer(resets=ALWAYS_RESETS) as server:
            started = time.monotonic()
            with self.assertRaises(testloop.TestLoopError):
                testloop.exchange(server.host, "/api/status")
            self.assertLess(time.monotonic() - started, QUICK_GIVE_UP_SECONDS + LATE_SECONDS)
            self.assertGreater(server.requests, 1)

    def test_a_request_not_safe_to_repeat_is_sent_once(self):
        with ResettingServer(resets=1) as server:
            with self.assertRaises(testloop.NoAnswer):
                testloop.exchange(server.host, "/api/reboot", b"", "POST")
            self.assertEqual(server.requests, 1)

    def test_an_http_error_is_an_answer(self):
        with ResettingServer(resets=0, status=FORBIDDEN) as server:
            with self.assertRaises(testloop.Refused) as raised:
                testloop.exchange(server.host, "/api/reboot", b"", "POST")
            self.assertEqual(raised.exception.status, FORBIDDEN)

    def test_a_body_cut_short_is_repeated_like_a_reset(self):
        with TruncatingServer() as server:
            self.assertEqual(testloop.exchange(server.host, "/api/test/screen")[0], TRUNCATING_BODY)
            self.assertEqual(server.requests, 2)

    def test_a_body_cut_short_of_a_request_not_safe_to_repeat_is_no_answer(self):
        with TruncatingServer() as server:
            with self.assertRaises(testloop.NoAnswer):
                testloop.exchange(server.host, "/api/reboot", b"", "POST")
            self.assertEqual(server.requests, 1)

    def test_a_record_holds_each_attempt_with_its_pieces_and_without_the_query(self):
        """The record a check keeps of a host's answers has the attempt cut short, with where its body stopped, and the
        whole one after it; a route's query, which holds the key a key request presses, is not in it."""
        self.addCleanup(testloop.RECORDS.clear)
        with TruncatingServer() as server:
            record = testloop.RECORDS[server.host] = testloop.AnswerRecord()
            testloop.exchange(server.host, RECORDED_PATH)
        cut, whole = record.attempts
        self.assertTrue(cut.cut())
        self.assertEqual((cut.received, cut.expected), (TRUNCATED_BYTES, len(TRUNCATING_BODY)))
        self.assertIn("IncompleteRead", cut.outcome)
        self.assertEqual(whole.outcome, testloop.OUTCOME_COMPLETE)
        self.assertFalse(whole.cut())
        self.assertNotIn(RECORDED_QUERY, record.text())
        self.assertIn("pieces (bytes in so far@seconds): %d@" % TRUNCATED_BYTES, record.text())
        self.assertIn("2 request attempts, 1 cut short", record.summary())

    def test_an_attempt_waits_longest_where_its_pieces_lie_furthest_apart(self):
        """The longest wait counts from the head, and the end from the last piece."""
        times = iter(RECORDED_TIMES)
        clock = unittest.mock.Mock(monotonic=lambda: next(times))
        with unittest.mock.patch.object(testloop, "time", clock):
            attempt = testloop.AnswerAttempt("GET", RECORDED_PATH)
            attempt.headed(RECORDED_BYTES)
            for size in RECORDED_PIECES:
                attempt.piece(size)
            attempt.end(testloop.OUTCOME_FAILED_FORMAT % ("IncompleteRead", "cut"))
        self.assertEqual(attempt.longest_wait(), RECORDED_LONGEST_WAIT)
        self.assertEqual(attempt.tail_seconds(), RECORDED_TAIL_SECONDS)
        self.assertTrue(attempt.cut())


class TimeoutTest(Quick):
    """Every attempt of a request ends: an answer that never ends and a name
    that never resolves count as no answer."""

    def setUp(self):
        super().setUp()
        testloop.ANSWERING.clear()
        self.addCleanup(testloop.ANSWERING.clear)
        testloop.RETRY_SECONDS = QUICK_GIVE_UP_SECONDS
        for name, value in (("ANSWER_DEADLINE_SECONDS", QUICK_ANSWER_DEADLINE_SECONDS),
                            ("RESOLVE_TIMEOUT_SECONDS", QUICK_RESOLVE_SECONDS)):
            limit = unittest.mock.patch.object(testloop, name, value, create=True)
            limit.start()
            self.addCleanup(limit.stop)

    def test_an_answer_that_never_ends_is_no_answer(self):
        with TricklingServer() as server:
            raised = ends(self, testloop.exchange, server.host, "/api/test/screen")
        self.assertIsInstance(raised, testloop.NoAnswer)

    def test_an_answer_given_its_own_seconds_ends_at_them(self):
        """A request given seconds of its own for its answer waits that long
        rather than ANSWER_DEADLINE_SECONDS, and names them when it ends."""
        with TricklingServer() as server:
            def download():
                """The request with OWN_ANSWER_SECONDS."""
                testloop.exchange(server.host, "/api/test/profile", answer_seconds=OWN_ANSWER_SECONDS)

            started = time.monotonic()
            raised = ends(self, download)
            waited = time.monotonic() - started
        self.assertIsInstance(raised, testloop.NoAnswer)
        self.assertGreaterEqual(waited, OWN_ANSWER_SECONDS)
        self.assertIn("within %s s" % OWN_ANSWER_SECONDS, str(raised))

    def test_a_name_that_never_resolves_is_no_answer(self):
        released = threading.Event()
        self.addCleanup(released.set)

        def getaddrinfo(*arguments, **named):
            """A resolver that does not answer until the test has ended."""
            released.wait()
            raise OSError("released")

        with unittest.mock.patch.object(testloop.socket, "getaddrinfo", getaddrinfo):
            raised = ends(self, testloop.exchange, LEASED_PI_FULL_NAME, "/api/status")
        self.assertIsInstance(raised, testloop.NoAnswer)


class AddressTest(Quick):
    def setUp(self):
        super().setUp()
        testloop.ANSWERING.clear()

    def tearDown(self):
        testloop.ANSWERING.clear()
        super().tearDown()

    def stand_in(self, *ports):
        """Has every name resolve to 127.0.0.1 at PORTS, in turn; returns the
        names looked up."""
        looked_up = []

        def addresses(host):
            looked_up.append(host)
            return [("127.0.0.1", port) for port in ports]

        testloop.addresses = addresses
        return looked_up

    def test_a_name_is_reached_at_the_address_that_answers_and_kept(self):
        with ResettingServer(resets=0) as server:
            looked_up = self.stand_in(closed_port(), port_of(server))
            self.assertEqual(testloop.exchange("next4.fritz.box", "/api/status")[0], b"ok")
            self.assertEqual(testloop.exchange("next4.fritz.box", "/api/status")[0], b"ok")
            self.assertEqual(looked_up, ["next4.fritz.box"])
            self.assertEqual(server.requests, 2)

    def test_an_address_that_stops_answering_is_looked_up_again(self):
        with ResettingServer(resets=0) as first:
            self.stand_in(port_of(first))
            self.assertEqual(testloop.exchange("next4.fritz.box", "/api/status")[0], b"ok")
        with ResettingServer(resets=0, body=b"moved") as second:
            looked_up = self.stand_in(port_of(second))
            self.assertEqual(testloop.exchange("next4.fritz.box", "/api/status")[0], b"moved")
            self.assertEqual(looked_up, ["next4.fritz.box"])

    def test_no_address_that_answers_is_no_answer(self):
        self.stand_in(closed_port())
        with self.assertRaises(testloop.NoAnswer):
            testloop.exchange("next4.fritz.box", "/api/reboot", b"", "POST")

    def test_a_host_without_a_port_is_reached_at_the_admins_port(self):
        addresses = self.saved["addresses"]
        self.assertEqual(addresses("127.0.0.1"), [("127.0.0.1", ADMIN_PORT)])
        self.assertEqual(addresses("127.0.0.1:%d" % ADMIN_PORT), [("127.0.0.1", ADMIN_PORT)])

    def test_the_admin_port_matches_the_kernel(self):
        with open(os.path.join(testloop.ROOT, WEB_ADDRESS_HEADER), encoding="utf-8") as header:
            text = header.read()
        found = re.search(PORT_DEFINITION % "kAdminPort", text)
        self.assertIsNotNone(found, WEB_ADDRESS_HEADER)
        self.assertEqual(int(found.group(1)), ADMIN_PORT)
        self.assertEqual(testloop.DEFAULT_ADMIN_PORT, ADMIN_PORT)


def port_of(server):
    """The port a ResettingServer listens on."""
    return int(server.host.rsplit(":", 1)[1])


def closed_port():
    """A port on 127.0.0.1 nothing listens on, as the address a Pi no longer
    has."""
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class SessionTest(Quick):
    def test_a_request_signs_in_once_and_says_where_it_comes_from(self):
        with StandInAdmin() as admin:
            self.assertEqual(testloop.request(admin.host, "/api/status"), b"ok")
            self.assertEqual(testloop.request(admin.host, "/api/test/key?usage=4", b"", "POST"), b"ok")
            self.assertEqual(admin.paths("POST"), ["/api/session", "/api/test/key?usage=4"])
            session_call, key_call = [call for call in admin.calls if call[0] == "POST"]
            self.assertEqual(json.loads(session_call[2]), {"password": PASSWORD})
            self.assertEqual(key_call[3], "http://" + admin.host)
            self.assertEqual({call[4] for call in admin.calls if call[1] != "/api/session"}, {"s1"})

    def test_a_forgotten_session_is_made_again_once(self):
        with StandInAdmin() as admin:
            testloop.request(admin.host, "/api/status")
            admin.forget()
            self.assertEqual(testloop.request(admin.host, "/api/status"), b"ok")
            self.assertEqual(admin.paths("POST"), ["/api/session", "/api/session"])
            self.assertEqual(admin.paths("GET"), ["/api/status", "/api/status", "/api/status"])

    def test_a_wrong_password_is_tried_once(self):
        os.environ[testloop.PASSWORD_VARIABLE] = WRONG_PASSWORD
        with StandInAdmin() as admin:
            with self.assertRaises(testloop.Refused) as raised:
                testloop.request(admin.host, "/api/status")
            self.assertEqual(raised.exception.reason, "password.refused")
            self.assertEqual(admin.paths("POST"), ["/api/session"])

    def test_a_refusal_for_another_reason_is_not_repeated(self):
        with StandInAdmin() as admin:
            with self.assertRaises(testloop.Refused) as raised:
                testloop.request(admin.host, "/api/conflict", b"", "POST")
            self.assertEqual(raised.exception.reason, REASON_CONFLICT)
            self.assertEqual(admin.paths("POST").count("/api/conflict"), 1)

    def test_the_password_comes_from_the_variable_or_from_a_file(self):
        self.assertEqual(testloop.admin_password(), PASSWORD)
        del os.environ[testloop.PASSWORD_VARIABLE]
        with self.assertRaises(testloop.TestLoopError):
            testloop.admin_password()
        with tempfile.NamedTemporaryFile("w", suffix=".password") as password_file:
            password_file.write("%s\nsecond line\n" % PASSWORD)
            password_file.flush()
            os.environ[testloop.PASSWORD_FILE_VARIABLE] = password_file.name
            self.assertEqual(testloop.admin_password(), PASSWORD)


    def test_without_either_variable_the_password_comes_from_the_default_file(self):
        del os.environ[testloop.PASSWORD_VARIABLE]
        with self.assertRaises(testloop.TestLoopError) as raised:
            testloop.admin_password()
        self.assertIn(self.default_password_file, str(raised.exception))
        with open(self.default_password_file, "w", encoding="utf-8") as password_file:
            password_file.write("%s\nsecond line\n" % PASSWORD)
        self.assertEqual(testloop.admin_password(), PASSWORD)

    def test_either_variable_comes_before_the_default_file(self):
        with open(self.default_password_file, "w", encoding="utf-8") as password_file:
            password_file.write(WRONG_PASSWORD + "\n")
        self.assertEqual(testloop.admin_password(), PASSWORD)
        del os.environ[testloop.PASSWORD_VARIABLE]
        with tempfile.NamedTemporaryFile("w", suffix=".password") as named_file:
            named_file.write(PASSWORD + "\n")
            named_file.flush()
            os.environ[testloop.PASSWORD_FILE_VARIABLE] = named_file.name
            self.assertEqual(testloop.admin_password(), PASSWORD)

    def test_a_pi_without_a_password_is_given_one_and_signed_in(self):
        with StandInAdmin(claimed=False) as admin:
            self.assertTrue(testloop.claim(admin.host))
            self.assertTrue(admin.claimed)
            self.assertEqual(testloop.request(admin.host, "/api/status"), b"ok")
            self.assertEqual(admin.paths("POST"), ["/api/password"])
            claims = [call for call in admin.calls if call[1] == "/api/password"]
            self.assertEqual(json.loads(claims[0][2]), {"password": PASSWORD, "code": CLAIM_CODE})

    def test_a_claim_code_the_screen_shows_a_moment_later_is_waited_for(self):
        with StandInAdmin(claimed=False, hidden=2) as admin:
            self.assertEqual(testloop.claim_code(admin.host), CLAIM_CODE)
            self.assertEqual(admin.paths("GET"), [CLAIM_CODE_ROUTE] * 3)

    def test_a_claim_code_that_never_shows_is_refused_at_the_deadline(self):
        with StandInAdmin(claimed=False, hidden=1000) as admin:
            with self.assertRaises(testloop.Refused) as raised:
                testloop.claim_code(admin.host)
            self.assertEqual(raised.exception.reason, testloop.REASON_NO_CLAIM_CODE)
            self.assertGreater(len(admin.paths("GET")), 1)

    def test_a_pi_with_a_password_is_left_alone(self):
        with StandInAdmin(claimed=True) as admin:
            self.assertFalse(testloop.claim(admin.host))
            self.assertEqual(admin.paths("POST"), [])


class PasswordTest(Quick):
    """A check signs in with a password of its own, tells a refused password from a session that ended, chooses a new
    password with a session, and has the requests after it sign in with the password it gave the Pi."""

    def test_a_sign_in_hands_out_a_session_that_holds_and_is_not_kept(self):
        with StandInAdmin() as admin:
            cookie = testloop.sign_in(admin.host, PASSWORD)
            self.assertTrue(testloop.signed_in(admin.host, cookie))
            self.assertEqual(testloop.SESSIONS, {})
            self.assertEqual(json.loads(admin.calls[0][2]), {"password": PASSWORD})

    def test_signing_out_another_session_leaves_the_kept_one_signed_in(self):
        with StandInAdmin() as admin:
            kept = testloop.session(admin.host)
            another = testloop.another_session(admin.host)
            self.assertNotEqual(another, kept)
            self.assertEqual(testloop.SESSIONS, {admin.host: kept})
            testloop.sign_out(admin.host, another)
            self.assertFalse(testloop.signed_in(admin.host, another))
            self.assertTrue(testloop.signed_in(admin.host, kept))
            ends = [call for call in admin.calls if call[1] == testloop.SESSION_END_ROUTE]
            self.assertEqual([(call[0], call[4]) for call in ends], [("POST", another.partition("=")[2])])

    def test_a_wrong_password_is_refused_and_told_apart_from_the_right_one(self):
        with StandInAdmin() as admin:
            self.assertTrue(testloop.password_refused(admin.host, WRONG_PASSWORD))
            self.assertFalse(testloop.password_refused(admin.host, PASSWORD))
            with self.assertRaises(testloop.Refused) as raised:
                testloop.sign_in(admin.host, WRONG_PASSWORD)
            self.assertEqual(raised.exception.reason, testloop.REASON_PASSWORD_REFUSED)

    def test_a_refusal_for_another_reason_is_no_refused_password(self):
        with ResettingServer(resets=0, body=json.dumps({"reason": REASON_CONFLICT}).encode("utf-8"),
                             status=CONFLICT) as server:
            with self.assertRaises(testloop.Refused):
                testloop.password_refused(server.host, PASSWORD)

    def test_a_session_the_admin_never_handed_out_does_not_hold(self):
        with StandInAdmin() as admin:
            self.assertFalse(testloop.signed_in(admin.host, "previously_session=never"))

    def test_a_new_password_ends_every_session_and_refuses_the_old_password(self):
        with StandInAdmin() as admin:
            before = testloop.sign_in(admin.host, PASSWORD)
            after = testloop.choose_password(admin.host, before, NEW_PASSWORD)
            self.assertFalse(testloop.signed_in(admin.host, before))
            self.assertTrue(testloop.signed_in(admin.host, after))
            self.assertTrue(testloop.password_refused(admin.host, PASSWORD))
            self.assertFalse(testloop.password_refused(admin.host, NEW_PASSWORD))
            chosen = [call for call in admin.calls if call[1] == testloop.PASSWORD_ROUTE]
            self.assertEqual([(json.loads(call[2]), call[4]) for call in chosen],
                             [({"password": NEW_PASSWORD}, before.partition("=")[2])])

    def test_a_new_password_without_a_session_is_refused_and_sent_once(self):
        with StandInAdmin() as admin:
            with self.assertRaises(testloop.Refused) as raised:
                testloop.choose_password(admin.host, "previously_session=never", NEW_PASSWORD)
            self.assertEqual(raised.exception.reason, testloop.REASON_PASSWORD_REQUIRED)
            self.assertEqual(admin.paths("POST"), [testloop.PASSWORD_ROUTE])
            self.assertEqual(admin.password, PASSWORD)

    def test_the_requests_after_a_new_password_sign_in_with_the_one_the_check_gave(self):
        with StandInAdmin() as admin:
            testloop.request(admin.host, "/api/status")
            testloop.choose_password(admin.host, testloop.SESSIONS[admin.host], NEW_PASSWORD)
            testloop.PASSWORDS[admin.host] = NEW_PASSWORD
            self.assertEqual(testloop.request(admin.host, "/api/status"), b"ok")
            sign_ins = [json.loads(call[2]) for call in admin.calls if call[:2] == ("POST", testloop.SESSION_ROUTE)]
            self.assertEqual(sign_ins, [{"password": PASSWORD}, {"password": NEW_PASSWORD}])


class TakeOverTest(Quick):
    """claim takes a Pi over that has the fleet user's password, on a release as on a test build, leaves one alone
    that has the admin password, and says so where a Pi has neither, without ever showing a password."""

    def write_secrets(self, text):
        """Writes TEXT as the secrets file the tests read (testloop.SECRETS_FILE)."""
        with open(testloop.SECRETS_FILE, "w", encoding="utf-8") as secrets:
            secrets.write(text)

    def fleet_admin(self):
        """A stand-in admin that has the fleet user's password, which the secrets file names."""
        self.write_secrets("OTHER=unread\nexport %s=%s\n" % (testloop.FLEET_PASSWORD_KEY, shlex.quote(FLEET_PASSWORD)))
        admin = StandInAdmin()
        admin.password = FLEET_PASSWORD
        return admin

    def sign_ins(self, admin):
        """The passwords ADMIN was asked to sign in with, in order."""
        return [json.loads(call[2])["password"] for call in admin.calls if call[:2] == ("POST", testloop.SESSION_ROUTE)]

    def claim_output(self, host):
        """What the claim command prints for HOST."""
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            testloop.run_claim(host, [])
        return output.getvalue()

    def test_a_pi_with_the_fleet_users_password_takes_the_admin_password(self):
        with self.fleet_admin() as admin:
            self.assertTrue(testloop.take_over(admin.host))
            self.assertEqual(admin.password, PASSWORD)
            self.assertEqual(self.sign_ins(admin), [PASSWORD, FLEET_PASSWORD])
            self.assertEqual(admin.paths("POST"), [testloop.SESSION_ROUTE] * 2 + [testloop.PASSWORD_ROUTE])
            self.assertNotIn(CLAIM_CODE_ROUTE, admin.paths("GET"))
            # The session the admin handed out with the new password is kept: the next request signs in no more.
            self.assertEqual(testloop.request(admin.host, "/api/status"), b"ok")
            self.assertEqual(len(self.sign_ins(admin)), 2)

    def test_a_pi_with_the_admin_password_is_left_alone_and_no_secret_is_read(self):
        with StandInAdmin() as admin:
            self.assertFalse(os.path.exists(testloop.SECRETS_FILE))
            self.assertFalse(testloop.take_over(admin.host))
            self.assertEqual(admin.password, PASSWORD)
            self.assertEqual(admin.paths("POST"), [testloop.SESSION_ROUTE])

    def test_a_pi_with_neither_password_is_named_after_two_sign_ins_without_a_password(self):
        with self.fleet_admin() as admin:
            admin.password = WRONG_PASSWORD
            with self.assertRaises(testloop.TestLoopError) as raised:
                testloop.take_over(admin.host)
            self.assertNotIsInstance(raised.exception, testloop.Refused)
            self.assertIn(testloop.FLEET_PASSWORD_KEY, str(raised.exception))
            for password in (PASSWORD, FLEET_PASSWORD, WRONG_PASSWORD):
                self.assertNotIn(password, str(raised.exception))
            self.assertEqual(self.sign_ins(admin), [PASSWORD, FLEET_PASSWORD])
            self.assertEqual(admin.password, WRONG_PASSWORD)

    def test_a_secrets_file_without_the_key_is_named_by_its_key(self):
        self.write_secrets("OTHER=unread\n")
        with self.assertRaises(testloop.TestLoopError) as raised:
            testloop.fleet_password()
        self.assertIn(testloop.FLEET_PASSWORD_KEY, str(raised.exception))
        self.assertNotIn("unread", str(raised.exception))

    def test_a_missing_secrets_file_is_a_failed_step(self):
        with self.assertRaises(testloop.TestLoopError) as raised:
            testloop.fleet_password()
        self.assertIn(testloop.SECRETS_FILE, str(raised.exception))

    def test_the_claim_command_says_which_of_the_three_it_was_and_shows_no_password(self):
        with StandInAdmin(claimed=False) as unclaimed, self.fleet_admin() as fleet, StandInAdmin() as claimed:
            outputs = [self.claim_output(admin.host) for admin in (unclaimed, fleet, claimed)]
            self.assertEqual(outputs,
                             ["%s has the admin password now.\n" % unclaimed.host,
                              "%s had the fleet user's password and has the admin password now.\n" % fleet.host,
                              "%s has the admin password already.\n" % claimed.host])
            self.assertEqual([admin.password for admin in (unclaimed, fleet, claimed)], [PASSWORD] * 3)
            # A Pi just claimed is not signed in to a second time.
            self.assertEqual(unclaimed.paths("POST"), [testloop.PASSWORD_ROUTE])


class TypingTest(unittest.TestCase):
    """Text is typed with one key a character, with Shift where the US keyboard takes it, and a character no key types
    is refused."""

    def test_letters_and_digits_are_their_keys(self):
        self.assertEqual(testloop.typing_usages(TYPED_TEXT), TYPED_USAGES)
        self.assertEqual(testloop.typing_usages(""), [])

    def test_a_character_that_takes_shift_is_refused_without_it(self):
        for character in SHIFTED_CHARACTERS:
            with self.subTest(character=character), self.assertRaises(testloop.TestLoopError):
                testloop.typing_usages("a" + character)

    def test_capitals_and_symbols_take_shift_where_the_layout_does(self):
        self.assertEqual(testloop.typed_keys(SHIFTED_TEXT), SHIFTED_KEYS)

    def test_a_character_no_key_types_is_refused(self):
        with self.assertRaises(testloop.TestLoopError):
            testloop.typed_keys("a" + UNTYPED_CHARACTER)

    def test_text_is_typed_with_shift_held_where_it_takes_it(self):
        sent = []
        with unittest.mock.patch.object(testloop, "key", lambda host, usage, pressed=testloop.KEY_TAPPED:
                                        sent.append((usage, pressed))):
            testloop.type_text(LEASED_PI, "aB")
        self.assertEqual(sent, [(0x04, testloop.KEY_TAPPED), (testloop.USAGE_LEFT_SHIFT, testloop.KEY_PRESSED),
                                (0x05, testloop.KEY_TAPPED), (testloop.USAGE_LEFT_SHIFT, testloop.KEY_RELEASED)])


class KeyWithShiftTest(unittest.TestCase):
    """A key is pressed while Shift is held, and Shift is let go also where the key's request fails."""

    def sent_keys(self, failing_usage=None):
        """The (usage, pressed) pairs key_with_shift() sends for Tab, where the request for FAILING_USAGE fails."""
        sent = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            query = dict(pair.split("=") for pair in path.partition("?")[2].split("&"))
            usage, pressed = int(query["usage"]), int(query["pressed"])
            sent.append((usage, pressed))
            if usage == failing_usage:
                raise testloop.TestLoopError("the key was not taken")
            return b""

        with unittest.mock.patch.object(testloop, "request", request):
            try:
                testloop.key_with_shift(LEASED_PI, testloop.USAGE_TAB)
            except testloop.TestLoopError:
                pass
        return sent

    def test_shift_is_held_around_the_key(self):
        self.assertEqual(self.sent_keys(), [(testloop.USAGE_LEFT_SHIFT, testloop.KEY_PRESSED),
                                            (testloop.USAGE_TAB, testloop.KEY_TAPPED),
                                            (testloop.USAGE_LEFT_SHIFT, testloop.KEY_RELEASED)])

    def test_shift_is_let_go_where_the_key_fails(self):
        self.assertEqual(self.sent_keys(testloop.USAGE_TAB)[-1], (testloop.USAGE_LEFT_SHIFT, testloop.KEY_RELEASED))


class PutTest(Quick):
    def test_the_kernel_goes_whole_in_one_request(self):
        kernel = bytes(range(TEST_KERNEL_BYTES))
        with tempfile.NamedTemporaryFile(suffix=".img") as kernel_file, StandInAdmin() as admin:
            kernel_file.write(kernel)
            kernel_file.flush()
            testloop.put(admin.host, kernel_file.name)
            sent = [call for call in admin.calls if call[1].partition("?")[0] == KERNEL_ROUTE]
        self.assertEqual([(call[0], call[1], call[2]) for call in sent], [("POST", KERNEL_ROUTE, kernel)])


class BoardTest(unittest.TestCase):
    """The board and kernel file of each test Pi, by the model its status names."""

    def test_each_test_pi_gets_its_boards_kernel(self):
        for model, expected in ((MODEL_PI4, ("4", "previously-pi4.img")), (MODEL_PI5, ("5", "previously-pi5.img")),
                                (MODEL_PI500, ("5", "previously-pi5.img")),
                                ("Raspberry Pi CM4", ("4", "previously-pi4.img")),
                                ("Compute Module 4", ("4", "previously-pi4.img"))):
            with self.subTest(model=model):
                self.assertEqual(testloop.board(model), expected)

    def test_a_model_without_a_kernel_is_refused(self):
        for model in (MODEL_WITHOUT_KERNEL, "Raspberry Pi CM4S", "Compute Module 40", "Raspberry Pi CM5"):
            with self.subTest(model=model), self.assertRaises(testloop.TestLoopError):
                testloop.board(model)


class DeployTest(Quick):
    def stand_ins(self, reboot_error, state=None, log=""):
        """A Pi 5 that restarts on the reboot request, whose reply is
        REBOOT_ERROR raised, or a reply for None, whose structured state is
        STATE ({} for None) and whose log is LOG. Returns the paths
        requested."""
        requested = []
        restarted = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            if path == testloop.STATUS_ROUTE:
                # The wait for the new boot asks for the status with a single attempt (testloop.status_once()).
                return json.dumps(status(host)).encode("utf-8")
            requested.append(path)
            if path == testloop.SYSTEM_STATE_ROUTE:
                return json.dumps(state or {}).encode("utf-8")
            restarted.append(True)
            if reboot_error is not None:
                raise reboot_error
            return b"{}"

        testloop.read_log = lambda host: log

        def status(host):
            boot = BOOT_AFTER if restarted else BOOT_BEFORE
            return {"model": "Raspberry Pi 5", "boot": boot, "commit": "abc", "test_build": True}

        testloop.request = request
        testloop.status = status
        testloop.put = lambda host, path: None
        testloop.shutdown = lambda host: None
        return requested

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.kernel = write_kernel(folder.name, CLEAN_BANNER)

    def test_a_restart_without_a_reply_counts(self):
        requested = self.stand_ins(testloop.NoAnswer("POST /api/reboot: timed out"))
        with contextlib.redirect_stdout(io.StringIO()) as printed:
            after = testloop.deploy("next5", self.kernel, expected_git="abc")
        self.assertEqual(after["boot"], BOOT_AFTER)
        self.assertEqual(requested, ["/api/reboot"])
        self.assertIn("waiting for the restart", printed.getvalue())

    def test_an_http_error_to_the_reboot_request_fails(self):
        self.stand_ins(testloop.TestLoopError("POST /api/reboot: 403 missing header"))
        with self.assertRaises(testloop.TestLoopError):
            testloop.deploy("next5", self.kernel, expected_git="abc")

    def without_shutdown(self, state, log=""):
        """What deploy() without a shutdown prints on a Pi whose structured
        state is STATE and whose log is LOG."""
        self.stand_ins(None, state, log)
        with contextlib.redirect_stdout(io.StringIO()) as printed:
            testloop.deploy("next5", self.kernel, without_shutdown=True)
        return printed.getvalue()

    def test_without_a_shutdown_a_line_says_where_nextstep_is_up(self):
        self.assertIn(NOT_SHUT_DOWN_LINE, self.without_shutdown(NEXTSTEP_UP))

    def test_without_a_shutdown_no_line_after_nextstep_switched_the_next_off(self):
        self.assertNotIn(NOT_SHUT_DOWN_LINE, self.without_shutdown(NEXT_OFF, CLEAN_OFF_LOG))

    def test_without_a_shutdown_a_line_after_the_admin_switched_the_next_off_at_once(self):
        # The state says switched off either way, and only the log tells that
        # NeXTSTEP did not shut down.
        self.assertIn(NOT_SHUT_DOWN_LINE, self.without_shutdown(NEXT_OFF, AT_ONCE_LOG))

    def test_a_kernel_the_firmware_does_not_load_is_refused_before_anything_but_its_status(self):
        requested = self.stand_ins(None)
        reached = []
        testloop.put = lambda host, path: reached.append("put")
        testloop.shutdown = lambda host: reached.append("shutdown")
        with tempfile.TemporaryDirectory() as folder:
            kernel = write_kernel(folder, CLEAN_BANNER, UNLOADED_KERNEL)
            with self.assertRaises(testloop.TestLoopError) as raised:
                testloop.deploy("next5", kernel)
        self.assertIn("previously-pi5.img", str(raised.exception))
        self.assertEqual((requested, reached), ([], []))


class NativeActionTest(Quick):
    """A native Previous action is posted once and says whether Previous took it."""

    def answered(self, answer):
        """What native_action() returns where the admin answers ANSWER, and the
        requests it sent, as (path, data, method, repeatable)."""
        sent = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            sent.append((path, data, method, repeatable))
            return json.dumps(answer).encode("utf-8")

        testloop.request = request
        return testloop.native_action("next5", ACTION_ROUTE), sent

    def test_a_taken_request_is_accepted_and_sent_once_without_repeats(self):
        returned, sent = self.answered({testloop.ACCEPTED_MEMBER: True})
        self.assertEqual(returned, (True, None))
        self.assertEqual(sent, [(ACTION_ROUTE, b"", "POST", None)])

    def test_a_refused_request_gives_its_reason(self):
        returned, _ = self.answered({testloop.ACCEPTED_MEMBER: False, testloop.REASON_MEMBER: REASON_PREVIOUS_BUSY})
        self.assertEqual(returned, (False, REASON_PREVIOUS_BUSY))


class DirtyKernelTest(Quick):
    def stand_ins(self):
        """Every step that reaches the Pi, each recorded in the list returned."""
        reached = []
        testloop.status = lambda host: reached.append("status") or {"model": "Raspberry Pi 5", "boot": BOOT_BEFORE}
        testloop.shutdown = lambda host: reached.append("shutdown")
        testloop.put = lambda host, path: reached.append("put")
        testloop.request = lambda host, path, *arguments, **named: reached.append(path) or b"{}"
        testloop.RESTART_WAIT_SECONDS = QUICK_GIVE_UP_SECONDS
        return reached

    def test_a_dirty_kernel_is_refused_before_anything_reaches_the_pi(self):
        for banner in (DIRTY_BANNER, TIMED_DIRTY_BANNER):
            reached = self.stand_ins()
            with tempfile.TemporaryDirectory() as folder:
                kernel = write_kernel(folder, banner)
                with self.assertRaises(testloop.TestLoopError) as raised:
                    testloop.deploy("next5", kernel, without_shutdown=True)
            self.assertEqual(reached, [])
            self.assertIn(banner, str(raised.exception))

    def test_run_refuses_a_tree_with_uncommitted_changes_before_it_builds(self):
        testloop.tree_commit = lambda: "6de246e-dirty"
        with unittest.mock.patch.object(testloop.subprocess, "run") as built:
            with self.assertRaises(testloop.TestLoopError) as raised:
                testloop.build_test_kernel("5")
        built.assert_not_called()
        self.assertIn("6de246e-dirty", str(raised.exception))


class Leased(Quick):
    """Gives a test a lock folder of its own in place of /tmp/pi-locks, so it
    never reads or takes a lease another session has, and puts testloop's
    leases back after."""

    def setUp(self):
        super().setUp()
        root = tempfile.mkdtemp(prefix="testloop-test-locks-")
        self.addCleanup(shutil.rmtree, root, True)
        lock_root = unittest.mock.patch.object(pilock, "LOCK_ROOT", root)
        lock_root.start()
        self.addCleanup(lock_root.stop)
        self.addCleanup(testloop.LEASES.clear)

    def hold(self, who, minutes=LONG_LEASE_MINUTES):
        """Gives WHO LEASED_PI for MINUTES and presents its token to testloop."""
        lease = pilock.try_acquire_lease(pilock.LOCK_ROOT, who, LEASED_PI, minutes)
        self.assertIsNotNone(lease)
        self.assertEqual(lease[0], LEASED_PI)
        os.environ[pilock.TOKEN_VARIABLE] = lease[1]

    def stand_in_pi(self):
        """Has every request record its path in the list returned, without
        reaching anything."""
        sent = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            sent.append(path)
            return b"{}"

        def exchange(host, path, *arguments, **named):
            sent.append(path)
            return b"{}", {}

        testloop.request = request
        testloop.exchange = exchange
        return sent

    def main(self, *arguments):
        """What main(ARGUMENTS) returns, and what it wrote to stderr; nothing
        is built."""
        errors = io.StringIO()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(errors), \
                unittest.mock.patch.object(testloop.subprocess, "run") as built:
            returned = testloop.main(list(arguments))
        self.built = built.called
        return returned, errors.getvalue()


class CardTest(Leased):
    def requests(self, *arguments):
        """The requests main(ARGUMENTS) sends for SESSION, which holds
        LEASED_PI, as (path, method, repeatable), and what it returns."""
        sent = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            sent.append((path, method, repeatable))
            return b"{}"

        testloop.request = request
        returned, _ = self.main(*arguments, testloop.WHO_OPTION, SESSION)
        return sent, returned

    def setUp(self):
        super().setUp()
        self.hold(SESSION)

    def test_on_shows_the_test_card_and_off_the_next_again(self):
        self.assertEqual(self.requests("card", LEASED_PI, "on"),
                         ([("/api/test/card?show=1", "POST", True)], 0))
        self.assertEqual(self.requests("card", LEASED_PI, "off"),
                         ([("/api/test/card?show=0", "POST", True)], 0))

    def test_anything_else_sends_nothing(self):
        self.assertEqual(self.requests("card", LEASED_PI, "twice"), ([], testloop.EXIT_USAGE))


class LeaseTest(Leased):
    """Every command that reaches a Pi, status aside, runs only for the
    session that holds the Pi's lease with time left."""

    def test_only_the_two_cm4_names_share_next4_and_never_a_parallel_lease(self):
        self.hold(SESSION)
        _, other_token = pilock.try_acquire_lease(pilock.LOCK_ROOT, OTHER_SESSION, "next5", LONG_LEASE_MINUTES)
        for host in ("nextcm4.local", "nextcm4.fritz.box:8810"):
            testloop.require_lease(host, SESSION)
            with unittest.mock.patch.dict(os.environ, {pilock.TOKEN_VARIABLE: other_token}):
                testloop.require_lease("next5", OTHER_SESSION)
                for who in (SESSION, OTHER_SESSION):
                    with self.assertRaises(testloop.NoLease):
                        testloop.require_lease(host, who)
        for host in ("nextcm4", "nextcm4.local.evil", "nextcm4.fritz.box.", "nextcm40.local", "nextcm4.example",
                     "imager-nextcm4.fritz.box", PI_ADDRESS, "next5", "next500"):
            with self.subTest(host=host), self.assertRaises(testloop.NoLease):
                testloop.require_lease(host, SESSION)

    def test_cm4_rechecks_next4_before_retry_and_cached_connections(self):
        self.hold(SESSION)
        host = "nextcm4.local"
        testloop.LEASES[host] = SESSION

        def disconnect(request, timeout):
            self.assertEqual(request.host, "nextcm4.local:8810")
            pilock.release(pilock.LOCK_ROOT, LEASED_PI, SESSION, os.environ[pilock.TOKEN_VARIABLE])
            raise OSError("connection lost")

        with unittest.mock.patch.dict(testloop.ANSWERING, {host: (host, 8810)}), \
                unittest.mock.patch.object(testloop, "addresses", side_effect=AssertionError), \
                unittest.mock.patch.object(testloop.urllib.request, "urlopen", side_effect=disconnect) as send:
            with self.assertRaises(testloop.NoLease):
                testloop.exchange(host, testloop.STATUS_ROUTE)
            send.assert_called_once()
            testloop.ANSWERING[host] = (host, 8810)
            with self.assertRaises(testloop.NoLease):
                testloop.answering_address(host)

    def test_a_command_without_who_is_refused_and_sends_nothing(self):
        sent = self.stand_in_pi()
        self.hold(SESSION)
        returned, errors = self.main("key", LEASED_PI, str(testloop.USAGE_F10))
        self.assertEqual(returned, testloop.EXIT_NO_WHO)
        self.assertIn(testloop.WHO_OPTION, errors)
        self.assertEqual(sent, [])

    def test_a_command_for_a_session_without_the_lease_is_refused_and_sends_nothing(self):
        sent = self.stand_in_pi()
        returned, errors = self.main("key", LEASED_PI, str(testloop.USAGE_F10), testloop.WHO_OPTION, SESSION)
        self.assertEqual((returned, sent), (testloop.EXIT_NO_LEASE, []))
        self.assertIn(SESSION, errors)
        self.hold(OTHER_SESSION)
        returned, errors = self.main("key", LEASED_PI, str(testloop.USAGE_F10), testloop.WHO_OPTION, SESSION)
        self.assertEqual((returned, sent), (testloop.EXIT_NO_LEASE, []))
        self.assertIn(OTHER_SESSION, errors)

    def test_a_command_whose_lease_ran_out_is_refused_and_sends_nothing(self):
        sent = self.stand_in_pi()
        self.hold(SESSION, EXPIRED_LEASE_MINUTES)
        returned, _ = self.main("deploy", LEASED_PI, "previously-pi4.img", testloop.WHO_OPTION, SESSION)
        self.assertEqual((returned, sent, self.built), (testloop.EXIT_NO_LEASE, [], False))

    def test_a_pi_named_by_its_address_is_refused(self):
        sent = self.stand_in_pi()
        self.hold(SESSION)
        returned, _ = self.main("key", PI_ADDRESS, str(testloop.USAGE_F10), testloop.WHO_OPTION, SESSION)
        self.assertEqual((returned, sent), (testloop.EXIT_NO_LEASE, []))

    def test_a_command_for_the_holder_goes_through(self):
        sent = self.stand_in_pi()
        self.hold(SESSION)
        self.assertEqual(self.main("card", LEASED_PI, "on", testloop.WHO_OPTION, SESSION)[0], testloop.EXIT_OK)
        self.assertEqual(self.main(testloop.WHO_OPTION, SESSION, "card", LEASED_PI_FULL_NAME, "off")[0],
                         testloop.EXIT_OK)
        self.assertEqual(sent, ["/api/test/card?show=1", "/api/test/card?show=0"])

    def test_a_command_with_the_wrong_lease_token_is_refused(self):
        sent = self.stand_in_pi()
        self.hold(SESSION)
        os.environ[pilock.TOKEN_VARIABLE] = "wrong"
        returned, _ = self.main("card", LEASED_PI, "on", testloop.WHO_OPTION, SESSION)
        self.assertEqual((returned, sent), (testloop.EXIT_NO_LEASE, []))

    def test_status_needs_no_who(self):
        sent = self.stand_in_pi()
        self.assertEqual(self.main("status", LEASED_PI)[0], testloop.EXIT_OK)
        self.assertEqual(sent, ["/api/status"])

    def test_every_command_but_status_has_the_guard(self):
        sent = self.stand_in_pi()
        self.assertEqual([name for name, command in testloop.COMMANDS.items() if not command.needs_lease],
                         ["status"])
        self.hold(OTHER_SESSION)
        for name, command in testloop.COMMANDS.items():
            if not command.needs_lease:
                continue
            with self.subTest(command=name):
                self.assertEqual(self.main(name, LEASED_PI)[0], testloop.EXIT_NO_WHO)
                self.assertEqual(self.main(name, LEASED_PI, testloop.WHO_OPTION, SESSION)[0], testloop.EXIT_NO_LEASE)
                self.assertEqual((sent, self.built), ([], False))

    def test_a_lease_that_runs_out_during_a_command_stops_its_requests(self):
        # The lease is asked again before every request, and a wait that takes
        # a Pi that does not answer yet for one passes the refusal on.
        looked_up = []
        testloop.addresses = lambda host: looked_up.append(host) or [("127.0.0.1", closed_port())]
        testloop.LEASES[LEASED_PI] = SESSION
        started = time.monotonic()
        with self.assertRaises(testloop.NoLease):
            testloop.wait_for_screen(LEASED_PI, "workspace", LEASE_WAIT_SECONDS)
        self.assertLess(time.monotonic() - started, LEASE_WAIT_SECONDS)
        self.assertEqual(looked_up, [])


class AliasTest(Leased):
    """A check that reaches a Pi by another host than the one it was given (testloop.ALIASES), such as the name the Pi
    took, acts under the lease and the password of the Pi that host stands for, and a label kept for the Pi's address
    (testloop.FIXED_ADDRESSES) is reached at that address without a resolver."""

    def setUp(self):
        super().setUp()
        for table in (testloop.ALIASES, testloop.FIXED_ADDRESSES, testloop.ANSWERING):
            table.clear()
            self.addCleanup(table.clear)

    def test_a_host_stands_for_itself_unless_an_alias_names_another(self):
        self.assertEqual(testloop.leased_host(LEASED_PI_FULL_NAME), LEASED_PI_FULL_NAME)
        testloop.ALIASES[RENAMED_HOST] = LEASED_PI_FULL_NAME
        self.assertEqual(testloop.leased_host(RENAMED_HOST), LEASED_PI_FULL_NAME)

    def test_a_renamed_host_is_refused_without_the_lease_and_goes_through_with_it(self):
        testloop.ALIASES[RENAMED_HOST] = LEASED_PI_FULL_NAME
        testloop.LEASES[LEASED_PI_FULL_NAME] = SESSION
        with ResettingServer(resets=0) as server:
            testloop.FIXED_ADDRESSES[RENAMED_HOST] = ("127.0.0.1", port_of(server))
            with self.assertRaises(testloop.NoLease):
                testloop.exchange(RENAMED_HOST, "/api/status")
            self.assertEqual(server.requests, 0)
            self.hold(SESSION)
            self.assertEqual(testloop.exchange(RENAMED_HOST, "/api/status")[0], b"ok")
            self.assertEqual(server.requests, 1)

    def test_a_renamed_host_of_a_pi_held_by_another_session_is_refused(self):
        testloop.ALIASES[RENAMED_HOST] = LEASED_PI_FULL_NAME
        testloop.LEASES[LEASED_PI_FULL_NAME] = SESSION
        self.hold(OTHER_SESSION)
        with ResettingServer(resets=0) as server:
            testloop.FIXED_ADDRESSES[RENAMED_HOST] = ("127.0.0.1", port_of(server))
            with self.assertRaises(testloop.NoLease) as raised:
                testloop.exchange(RENAMED_HOST, "/api/status")
            self.assertIn(OTHER_SESSION, str(raised.exception))
            self.assertEqual(server.requests, 0)

    def test_a_host_that_stands_for_no_test_pi_is_refused(self):
        testloop.ALIASES[RENAMED_HOST] = PI_ADDRESS
        self.hold(SESSION)
        with self.assertRaises(testloop.NoLease):
            testloop.require_lease(RENAMED_HOST, SESSION)

    def test_a_host_that_is_no_alias_is_asked_for_the_lease_it_has_always_been(self):
        self.hold(SESSION)
        testloop.require_lease(LEASED_PI_FULL_NAME, SESSION)
        with self.assertRaises(testloop.NoLease):
            testloop.require_lease(RENAMED_HOST, SESSION)

    def test_a_session_on_a_renamed_host_signs_in_with_the_password_given_for_the_pi_it_stands_for(self):
        testloop.ALIASES[RENAMED_HOST] = LEASED_PI_FULL_NAME
        testloop.PASSWORDS[LEASED_PI_FULL_NAME] = NEW_PASSWORD
        with StandInAdmin() as admin:
            admin.password = NEW_PASSWORD
            testloop.FIXED_ADDRESSES[RENAMED_HOST] = ("127.0.0.1", int(admin.host.rpartition(":")[2]))
            cookie = testloop.another_session(RENAMED_HOST)
            self.assertTrue(testloop.signed_in(RENAMED_HOST, cookie))

    def test_a_kept_address_is_returned_without_asking_the_resolver(self):
        testloop.FIXED_ADDRESSES[KEPT_ADDRESS_HOST] = KEPT_ADDRESS
        with unittest.mock.patch.object(testloop.socket, "getaddrinfo", side_effect=OSError("not asked")) as resolver:
            self.assertEqual(testloop.addresses(KEPT_ADDRESS_HOST), [KEPT_ADDRESS])
        resolver.assert_not_called()

    def test_a_label_without_a_kept_address_is_resolved_as_any_host(self):
        with unittest.mock.patch.object(testloop.socket, "getaddrinfo", side_effect=OSError("not asked")) as resolver:
            with self.assertRaises(OSError):
                testloop.addresses(KEPT_ADDRESS_HOST)
        resolver.assert_called()


class PowerPanelTest(Quick):
    def stand_ins(self, shows_after, workspace=True, off_after=None, menu_open=False):
        """The keys, the screen and the status: the panel shows once the
        power key was pressed SHOWS_AFTER times (never for None), the screen
        shows the Workspace with nothing in front of it if WORKSPACE, the
        NeXT stops running once OFF_AFTER keys were pressed (never for None,
        and from the start for 0), and the Cockpit shows if MENU_OPEN until
        its key is pressed."""
        presses = []

        def power_presses():
            return presses.count(testloop.USAGE_F10)

        def key(host, usage):
            presses.append(usage)

        def wait_for_screen(host, name, seconds):
            if shows_after is not None and power_presses() >= shows_after:
                return b"panel"
            time.sleep(seconds)
            raise testloop.TestLoopError("no %s" % name)

        def shows(host, name):
            if name == "power_panel":
                return shows_after is not None and power_presses() >= shows_after
            if name == "f12_menu":
                return menu_open and testloop.USAGE_F12 not in presses
            return workspace

        def runs(host):
            """False once OFF_AFTER keys were pressed, True for None."""
            return off_after is None or len(presses) < off_after

        testloop.key = key
        testloop.wait_for_screen = wait_for_screen
        testloop.shows = shows
        testloop.runs = runs
        testloop.require_test_build = lambda host: None
        return presses

    def test_the_power_key_is_pressed_again_until_the_panel_shows(self):
        presses = self.stand_ins(shows_after=PRESSES_UNTIL_PANEL)
        self.assertTrue(testloop.open_power_panel("next4"))
        self.assertEqual(presses, [testloop.USAGE_F10] * PRESSES_UNTIL_PANEL)

    def test_no_panel_gives_up_at_the_deadline(self):
        presses = self.stand_ins(shows_after=None)
        started = time.monotonic()
        with self.assertRaises(testloop.TestLoopError):
            testloop.open_power_panel("next4")
        self.assertLess(time.monotonic() - started, QUICK_PANEL_WAIT_SECONDS + LATE_SECONDS)
        self.assertGreaterEqual(len(presses), 2)

    def test_the_power_key_is_not_pressed_again_without_the_workspace(self):
        # Something is in front of the Workspace, the panel coming up, or
        # the NeXT starts: another press could switch it off.
        presses = self.stand_ins(shows_after=None, workspace=False)
        with self.assertRaises(testloop.TestLoopError):
            testloop.open_power_panel("next4")
        self.assertEqual(presses, [testloop.USAGE_F10])

    def test_the_power_key_is_not_pressed_again_once_the_next_is_off(self):
        # The status is asked before the screen: a key switches a NeXT that
        # is off on again, whatever the screen shows.
        presses = self.stand_ins(shows_after=None, off_after=1)
        self.assertFalse(testloop.open_power_panel("next4"))
        self.assertEqual(presses, [testloop.USAGE_F10])

    def test_shutdown_confirms_the_panel(self):
        presses = self.stand_ins(shows_after=1, off_after=2)
        testloop.shutdown("next4")
        self.assertEqual(presses, [testloop.USAGE_F10, testloop.USAGE_RETURN])

    def test_shutdown_presses_nothing_more_once_the_next_is_off(self):
        presses = self.stand_ins(shows_after=None, off_after=1)
        testloop.shutdown("next4")
        self.assertEqual(presses, [testloop.USAGE_F10])

    def test_shutdown_presses_nothing_on_a_next_that_is_off(self):
        # A key switches a NeXT that is off on again, Return on its Switched
        # Off panel too.
        presses = self.stand_ins(shows_after=1, off_after=0, menu_open=True)
        testloop.shutdown("next4")
        self.assertEqual(presses, [])

    def test_shutdown_closes_an_open_f12_menu_first(self):
        # The menu takes every key while it is open, the power key too.
        presses = self.stand_ins(shows_after=1, off_after=3, menu_open=True)
        testloop.shutdown("next4")
        self.assertEqual(presses, [testloop.USAGE_F12, testloop.USAGE_F10, testloop.USAGE_RETURN])

    def test_shutdown_presses_no_f12_without_the_menu(self):
        presses = self.stand_ins(shows_after=1, off_after=2)
        testloop.shutdown("next4")
        self.assertNotIn(testloop.USAGE_F12, presses)


class RotatedLogTest(Quick):
    """A NeXT that switches itself off while the Pi's log file rotates, so
    the file after the shutdown is shorter than the one before it."""

    def test_shutdown_sees_a_switch_off_while_the_log_rotated(self):
        presses = []

        def switched_off():
            """True once Return has confirmed the Power panel."""
            return testloop.USAGE_RETURN in presses

        testloop.key = lambda host, usage: presses.append(usage)
        testloop.shows = lambda host, name: name == "power_panel"
        testloop.require_test_build = lambda host: None
        testloop.read_log = lambda host: ROTATED_LOG if switched_off() else LOG_BEFORE_ROTATION
        testloop.status = lambda host: {"test_build": True, "running": not switched_off()}
        testloop.shutdown("next4")
        self.assertEqual(presses, [testloop.USAGE_RETURN])


class RestartTest(Quick):
    """restart() is the restart half of restart_into(): it sends no kernel."""

    def stand_ins(self):
        """A Pi that restarts on the reboot request and whose kernel goes onto its card in pieces; returns the list of
        the steps taken in order."""
        steps = []

        def status(host):
            return {"boot": BOOT_AFTER if "/api/reboot" in steps else BOOT_BEFORE, "commit": "abc", "test_build": True}

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            if path == testloop.STATUS_ROUTE:
                # The wait for the new boot asks for the status with a single attempt (testloop.status_once()).
                return json.dumps(status(host)).encode("utf-8")
            steps.append(path)
            return b"{}"

        testloop.request = request
        testloop.status = status
        testloop.put = lambda host, path: steps.append("put")
        return steps

    def test_restart_alone_sends_no_kernel(self):
        steps = self.stand_ins()
        after = testloop.restart("next5", "abc")
        self.assertEqual(after["boot"], BOOT_AFTER)
        self.assertEqual(steps, ["/api/reboot"])

    def test_restart_into_puts_the_kernel_and_then_restarts(self):
        steps = self.stand_ins()
        after = testloop.restart_into("next5", "previously-pi5.img", "abc")
        self.assertEqual(after["boot"], BOOT_AFTER)
        self.assertEqual(steps, ["put", "/api/reboot"])

    def test_restart_refuses_another_kernel_than_the_one_expected(self):
        self.stand_ins()
        with self.assertRaises(testloop.TestLoopError) as raised:
            testloop.restart("next5", "another")
        self.assertIn("another", str(raised.exception))


# The banner a start of the Pi writes, as the log holds it with its time (boards/raspberry-pi/kernel/pi_kernel.cpp), and
# the line of the first start's banner and of the second's in the logs the tests make.
FIRST_START_BANNER = "Nov 11 07:00:00.00 prvsly: Previously 0.2.0 (abc, Previous r1858)"
SECOND_START_BANNER = "Nov 11 08:00:00.00 prvsly: Previously 0.2.0 (def, Previous r1858)"
# A line of the log that is no banner.
BODY_LINE = "Nov 11 07:00:01.00 prvsly: the NeXT starts"
# The route of the admin's older log (kEntryLogOlder in interface/admin-listed-files/listed_files.hpp) and the reason it
# gives where there is none (kReasonListedFileUnavailable in interface/admin-listed-files/listed_file_routes.hpp).
OLDER_LOG_ROUTE = "/api/file/log-older"
REASON_FILE_UNAVAILABLE = "file.unavailable"


def log_text(*lines):
    """LINES as the text of a log file: each line ends with a line end."""
    return "".join(line + "\n" for line in lines)


class LogSinceStartTest(Quick):
    """The log's text from the last start on, from the current file or, where that begins after the start, from the
    older one and the current one."""

    def test_the_text_begins_at_the_banner_in_the_current_log(self):
        current = log_text(BODY_LINE, FIRST_START_BANNER, BODY_LINE)
        self.assertEqual(testloop.text_since_start(current, ""), log_text(FIRST_START_BANNER, BODY_LINE))

    def test_the_last_of_several_banners_counts(self):
        current = log_text(FIRST_START_BANNER, BODY_LINE, SECOND_START_BANNER, BODY_LINE)
        self.assertEqual(testloop.text_since_start(current, ""), log_text(SECOND_START_BANNER, BODY_LINE))

    def test_a_current_log_without_a_banner_continues_the_last_start_of_the_older_one(self):
        older = log_text(FIRST_START_BANNER, BODY_LINE, SECOND_START_BANNER, BODY_LINE)
        current = log_text(BODY_LINE, "Nov 11 09:00:00.00 prvsly: later")
        self.assertEqual(testloop.text_since_start(current, older),
                         log_text(SECOND_START_BANNER, BODY_LINE) + current)

    def test_no_banner_in_either_log_raises(self):
        with self.assertRaises(testloop.TestLoopError) as raised:
            testloop.text_since_start(log_text(BODY_LINE), log_text(BODY_LINE))
        self.assertIn(testloop.START_BANNER_MARK, str(raised.exception))

    def test_a_banner_alone_on_the_last_line_without_a_line_end_counts(self):
        self.assertEqual(testloop.text_since_start(BODY_LINE + "\n" + FIRST_START_BANNER, ""), FIRST_START_BANNER)

    def test_the_older_log_is_asked_only_where_the_current_one_has_no_banner(self):
        asked = []
        testloop.read_log = lambda host: log_text(FIRST_START_BANNER, BODY_LINE)
        testloop.read_older_log = lambda host: asked.append(host) or ""
        self.assertEqual(testloop.log_since_start("next5"), log_text(FIRST_START_BANNER, BODY_LINE))
        self.assertEqual(asked, [])
        testloop.read_log = lambda host: log_text(BODY_LINE)
        older_log = log_text(FIRST_START_BANNER)
        testloop.read_older_log = lambda host: asked.append(host) or older_log
        self.assertEqual(testloop.log_since_start("next5"), older_log + log_text(BODY_LINE))
        self.assertEqual(asked, ["next5"])


class OlderLogTest(Quick):
    """The older log comes through the admin's route for it, signed in, and is empty where the Pi has none."""

    def test_the_older_log_is_its_text(self):
        with StandInAdmin(bodies={OLDER_LOG_ROUTE: log_text(FIRST_START_BANNER).encode("utf-8")}) as admin:
            self.assertEqual(testloop.read_older_log(admin.host), log_text(FIRST_START_BANNER))
            self.assertEqual(admin.paths("GET"), [OLDER_LOG_ROUTE])

    def test_a_pi_without_an_older_log_gives_an_empty_one(self):
        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            raise testloop.Refused(method, path, NOT_FOUND, json.dumps({"ok": False, "reason": REASON_FILE_UNAVAILABLE}))

        testloop.request = request
        self.assertEqual(testloop.read_older_log("next5"), "")

    def test_any_other_refusal_is_passed_on(self):
        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            raise testloop.Refused(method, path, FORBIDDEN, json.dumps({"ok": False, "reason": "password.refused"}))

        testloop.request = request
        with self.assertRaises(testloop.Refused):
            testloop.read_older_log("next5")


# The config.txt the stand-in Pi holds, and the one a test sends in its place: each with the prefix line a kernel install
# needs (CardConfigReady() in interface/admin-kernel/kernel_place.hpp).
FIRMWARE_CONFIG = "[all]\n#os_prefix=kernel\n"
NEW_FIRMWARE_CONFIG = "[pi4]\narm_boost=1\n[all]\n#os_prefix=kernel\n"


class FirmwareConfigTest(Quick):
    """The card's config.txt is read as text, and replaced whole and read back."""

    def stand_in(self, keeps=True):
        """A Pi whose config.txt is FIRMWARE_CONFIG until a replacement, which it keeps where KEEPS. Returns the
        requests sent, as (path, data, method, repeatable)."""
        sent = []
        held = [FIRMWARE_CONFIG]

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            sent.append((path, data, method, repeatable))
            if method == "POST" and keeps:
                held[0] = data.decode("utf-8")
            return held[0].encode("utf-8") if method == "GET" else b'{"ok":true}'

        testloop.request = request
        return sent

    def test_the_file_is_read_as_text(self):
        sent = self.stand_in()
        self.assertEqual(testloop.firmware_config("next4"), FIRMWARE_CONFIG)
        self.assertEqual(sent, [(testloop.FIRMWARE_CONFIG_ROUTE, None, "GET", None)])

    def test_a_replacement_goes_whole_and_is_read_back(self):
        sent = self.stand_in()
        testloop.replace_firmware_config("next4", NEW_FIRMWARE_CONFIG)
        self.assertEqual(sent, [(testloop.FIRMWARE_CONFIG_ROUTE, NEW_FIRMWARE_CONFIG.encode("utf-8"), "POST", True),
                                (testloop.FIRMWARE_CONFIG_ROUTE, None, "GET", None)])

    def test_a_file_read_back_that_differs_fails(self):
        self.stand_in(keeps=False)
        with self.assertRaises(testloop.TestLoopError):
            testloop.replace_firmware_config("next4", NEW_FIRMWARE_CONFIG)


def testloop_names(path):
    """The names the Python script at PATH takes from testloop, as (line, name) in the order they stand: each NAME of
    `testloop.NAME`, under whatever name `import testloop as` gives the module, and each name of `from testloop import`.
    A script that does not import testloop gives none."""
    with open(path, encoding="utf-8") as script:
        tree = ast.parse(script.read(), path)
    aliases = {alias.asname or alias.name for node in ast.walk(tree) if isinstance(node, ast.Import)
               for alias in node.names if alias.name == TESTLOOP_MODULE}
    names = []
    for node in ast.walk(tree):
        if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name) and node.value.id in aliases:
            names.append((node.lineno, node.attr))
        elif isinstance(node, ast.ImportFrom) and node.module == TESTLOOP_MODULE:
            names.extend((node.lineno, alias.name) for alias in node.names)
    return sorted(names)


class ImporterTest(unittest.TestCase):
    """Every name a script in IMPORTER_FOLDERS takes from testloop is defined in it. The parts of a script that act on
    a Pi run only against a test Pi, so a name testloop.py no longer has would otherwise first fail there, half way
    through a shutdown."""

    def test_every_name_taken_from_testloop_is_defined_in_it(self):
        missing = []
        for folder in IMPORTER_FOLDERS:
            for entry in sorted(os.listdir(folder)):
                path = os.path.join(folder, entry)
                if not entry.endswith(SCRIPT_SUFFIX) or os.path.samefile(path, testloop.__file__):
                    continue
                missing.extend("%s:%d %s" % (os.path.relpath(path, testloop.ROOT), line, name)
                               for line, name in testloop_names(path) if not hasattr(testloop, name))
        self.assertEqual(missing, [])

    def test_the_names_are_found_however_the_script_takes_them(self):
        with tempfile.NamedTemporaryFile("w", suffix=SCRIPT_SUFFIX) as script:
            script.write("import testloop as loop\nfrom testloop import USAGE_F10\nloop.key(1)\nother.key(2)\n")
            script.flush()
            self.assertEqual(testloop_names(script.name), [(2, "USAGE_F10"), (3, "key")])


class KernelValuesTest(unittest.TestCase):
    """The keys' usages and the Cockpit's entries testloop gives the tests are the kernel's, so a change of the header
    or of the menu fails here rather than on a Pi or in the desktop simulator's run."""

    def read(self, relative):
        """The text of the file at RELATIVE, a path from the repository's root."""
        with open(os.path.join(testloop.ROOT, relative), encoding="utf-8") as source:
            return source.read()

    def test_the_usages_are_the_kernels(self):
        text = self.read(USAGES_HEADER)
        names = [name for name in dir(testloop) if name.startswith(USAGE_PREFIX) and name not in USAGES_OUTSIDE_THE_HEADER]
        self.assertTrue(names)
        for name in names:
            with self.subTest(usage=name):
                found = re.search(USAGE_DEFINITION % name, text)
                self.assertIsNotNone(found, "PRVSLY_%s is defined in %s" % (name, USAGES_HEADER))
                self.assertEqual(int(found.group(1), 16), getattr(testloop, name))

    def test_the_typed_keys_are_the_layouts(self):
        text = self.read(US_LAYOUT_SOURCE)
        for name, layout_name in LAYOUT_USAGES:
            with self.subTest(usage=name):
                found = re.search(LAYOUT_USAGE_DEFINITION % layout_name, text)
                self.assertIsNotNone(found, "%s is defined in %s" % (layout_name, US_LAYOUT_SOURCE))
                self.assertEqual(int(found.group(1), 16), getattr(testloop, name))
        digits = re.search(LAYOUT_DIGITS_DEFINITION, text)
        self.assertIsNotNone(digits, "kDigits is defined in %s" % US_LAYOUT_SOURCE)
        self.assertEqual(digits.group(1), testloop.DIGITS_ROW)
        shifted = re.search(LAYOUT_SHIFTED_DIGITS_DEFINITION, text)
        self.assertIsNotNone(shifted, "kShiftedDigits is defined in %s" % US_LAYOUT_SOURCE)
        self.assertEqual(shifted.group(1), testloop.SHIFTED_DIGITS_ROW)
        symbols = tuple((plain.removeprefix(ESCAPE), above.removeprefix(ESCAPE), int(usage, 16))
                        for plain, above, usage in re.findall(LAYOUT_SYMBOL_DEFINITION, text))
        self.assertEqual(symbols, testloop.SYMBOL_KEYS)
        self.assertEqual(len(testloop.LETTERS), LETTER_KEYS)
        self.assertEqual(testloop.LETTERS, "".join(sorted(set(testloop.LETTERS))))

    def test_the_entries_are_the_menus(self):
        text = self.read(MENU_STRUCTURE_SOURCE)
        start = text.index(ENTRIES_START)
        labels = re.findall(ENTRY_LABEL, text[start:text.index(ENTRIES_END, start)])
        for name, label in ENTRY_LABELS:
            with self.subTest(entry=name):
                self.assertEqual(labels[getattr(testloop, name)], label)
        self.assertEqual(len(labels), len(ENTRY_LABELS))
        for fan in (True, False):
            for embedded in (True, False):
                self.assertEqual(testloop.downs_to(testloop.ENTRY_STARTUP, fan, embedded),
                                 testloop.ENTRY_STARTUP - 1 + fan + embedded)
        with self.assertRaises(testloop.TestLoopError):
            testloop.downs_to(testloop.ENTRY_EMMC, False, False)

    def test_clicks_follow_the_command_across_both_gaps(self):
        menu = testloop.screens.layout_menu()
        for fan in (True, False):
            for embedded in (True, False):
                omitted = 0
                for entry, (left, top, width, height) in enumerate(menu["entries"]):
                    if (entry == testloop.ENTRY_COOLING and not fan) or (entry == testloop.ENTRY_EMMC and not embedded):
                        omitted += height
                        continue
                    self.assertEqual(testloop.menu_entry_middle(entry, fan, embedded),
                                     (testloop.screens.layout_pixel(left + width / 2),
                                      testloop.screens.layout_pixel(top + height / 2 - omitted)))

    def test_the_downs_count_the_rows_that_show(self):
        self.assertEqual(testloop.downs_to(testloop.ENTRY_ADMINISTRATION), testloop.ENTRY_ADMINISTRATION + 1)
        self.assertEqual(testloop.downs_to(testloop.ENTRY_ADMINISTRATION, True), testloop.ENTRY_ADMINISTRATION + 1)
        self.assertEqual(testloop.downs_to(testloop.ENTRY_COOLING, True), testloop.ENTRY_COOLING + 1)
        self.assertEqual(testloop.downs_to(testloop.ENTRY_RESTART_NEXT, True), testloop.ENTRY_RESTART_NEXT)
        self.assertEqual(testloop.downs_to(testloop.ENTRY_RESTART_NEXT), testloop.ENTRY_RESTART_NEXT - 1)
        with self.assertRaises(testloop.TestLoopError):
            testloop.downs_to(testloop.ENTRY_COOLING)

    def test_the_keys_to_an_entry_count_the_cooling_row(self):
        self.assertEqual(testloop.keys_to_open(testloop.ENTRY_HIDE, True),
                         [testloop.USAGE_DOWN] * testloop.ENTRY_HIDE + [testloop.USAGE_RETURN])
        self.assertEqual(testloop.keys_to_open(testloop.ENTRY_HIDE),
                         [testloop.USAGE_DOWN] * (testloop.ENTRY_HIDE - 1) + [testloop.USAGE_RETURN])

    def test_only_the_fan_boards_have_a_fan_connector(self):
        for model in testloop.FAN_CONNECTOR_MODELS:
            with self.subTest(model=model):
                self.assertTrue(testloop.fan_connector(model))
        for model in MODELS_WITHOUT_FAN:
            with self.subTest(model=model):
                self.assertFalse(testloop.fan_connector(model))


class StandInRun(Quick):
    """Runs the run command against stand-ins for the build, the deploy, the
    Pi's screen and the evidence it records, for the tests of what a run
    leaves behind."""

    # The commit the stand-in build is made from, and the content the
    # stand-in history has of a declared source.
    COMMIT = "abc1234"
    BLOBS = {"boards/raspberry-pi/storage/card.cpp": "0123abcd"}

    def recorded(self, workspace_shows=True, state=None):
        """What run records on a Pi 5 whose Workspace shows where
        WORKSPACE_SHOWS, and whose structured state is STATE ({} for None),
        as the arguments of each call of evidence.record(). The paths it
        saves the screenshot into go to self.screenshot_paths."""
        calls = []
        self.screenshot_paths = []

        def wait(host, name, seconds):
            if not workspace_shows:
                raise testloop.TestLoopError("the Workspace did not show")
            return b"P6"

        stand_ins = {"status": lambda host: {"model": "Raspberry Pi 5"},
                     "build_test_kernel": lambda raspi: ("previously-pi5.img", self.COMMIT),
                     "deploy": lambda host, path, expected_git=None: {"commit": expected_git},
                     "wait_for_screen": wait, "system_state": lambda host: state or {},
                     "save": lambda path, data: self.screenshot_paths.append(path)}
        with contextlib.ExitStack() as stack, contextlib.redirect_stdout(io.StringIO()):
            for name, stand_in in stand_ins.items():
                stack.enter_context(unittest.mock.patch.object(testloop, name, stand_in))
            stack.enter_context(unittest.mock.patch.object(testloop.evidence, "committed_blobs",
                                                           lambda paths, commit, root: dict(self.BLOBS)))
            stack.enter_context(unittest.mock.patch.object(testloop.evidence, "record",
                                                           lambda *arguments: calls.append(arguments)))
            try:
                testloop.run_run("next5", [])
            except testloop.TestLoopError:
                pass
        return calls


class RunEvidenceTest(StandInRun):
    """run writes its board's artifact for the coverage gate, with the
    scenarios it passed, and as passed only where it got through."""

    def test_a_run_that_gets_through_passes_its_scenarios(self):
        self.assertEqual(self.recorded(), [("pi5", self.COMMIT, [testloop.SCENARIO_DEPLOY, testloop.SCENARIO_WORKSPACE],
                                            True, self.BLOBS, testloop.ROOT)])

    def test_a_running_dimension_is_a_scenario_of_its_own(self):
        state = {testloop.DIMENSION_MEMBER: {testloop.HALTED_MEMBER: False}}
        self.assertIn(testloop.SCENARIO_DIMENSION, self.recorded(state=state)[0][2])
        halted = {testloop.DIMENSION_MEMBER: {testloop.HALTED_MEMBER: True}}
        self.assertNotIn(testloop.SCENARIO_DIMENSION, self.recorded(state=halted)[0][2])

    def test_a_run_that_fails_records_a_failure(self):
        """The deploy held, and the run still failed, so it proves nothing."""
        self.assertEqual(self.recorded(workspace_shows=False),
                         [("pi5", self.COMMIT, [testloop.SCENARIO_DEPLOY], False, self.BLOBS, testloop.ROOT)])


# The screenshot a run saves where it is given no file, as a path from the
# tree's root (tests/pi/testloop.py's SCREENSHOT_FILE).
DEFAULT_SCREENSHOT = os.path.join("build", "screen.ppm")
# The bytes a test saves, and the folders below a temporary one that do not
# exist yet, as the build/ of a tree that was never built.
SAVED_BYTES = b"P6 screenshot"
MISSING_FOLDERS = os.path.join("never", "built")


class ScreenshotTest(StandInRun):
    """A run given no file saves its screenshot into build/ of the tree,
    whatever folder it starts in, and saving makes a folder that is missing."""

    def test_a_run_given_no_file_saves_under_build_wherever_it_starts(self):
        started_in = os.getcwd()
        with tempfile.TemporaryDirectory() as elsewhere:
            os.chdir(elsewhere)
            try:
                self.recorded()
            finally:
                os.chdir(started_in)
        self.assertEqual(self.screenshot_paths, [os.path.join(testloop.ROOT, DEFAULT_SCREENSHOT)])

    def test_saving_makes_a_missing_folder(self):
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, MISSING_FOLDERS, "screen.ppm")
            testloop.save(path, SAVED_BYTES)
            with open(path, "rb") as saved:
                self.assertEqual(saved.read(), SAVED_BYTES)


if __name__ == "__main__":
    unittest.main()

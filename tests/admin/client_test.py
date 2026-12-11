#!/usr/bin/env python3
"""Calls the admin's HTTP API the way a browser does and checks what comes back.

The calls go to a base address, so the same cases run against the admin on the
desktop (`boards/desktop/admin/admin_server_test`, which starts one and runs
this) and against the admin on a Raspberry Pi. They are the cases of the
password and session routes, of the connection handling and of the routes
about the disks in `admin/tests/test_server.py`, as a client sees them, and
the configuration routes' and the software catalog's reads and refusals,
which change nothing on the machine. The cases about the disks name nothing
the card holds, so they change nothing on a Pi either.

The machine behind the address has no password yet: the cases claim it first,
with the claim code the machine shows on its screen, which `--claim-code` hands
them, and the last one locks the source out for five minutes. With `--slow` the cases
about the idle and the header deadlines run too; at the admin's deadlines they take
about fifteen seconds. An admin given shorter ones, as `admin_server_test` gives
its own, names them with `--idle-seconds` and `--header-seconds`.
With `--operate` the emulated NeXT is stopped, started and restarted, which on a
Pi shuts NeXTSTEP down and brings it back; every other case leaves it as it is,
and a picture of its screen that a case takes is deleted again.

    python3 tests/admin/client_test.py --base http://127.0.0.1:8810 --claim-code CODE [--slow [--idle-seconds S] [--header-seconds S]] [--operate] [--requests COUNT [--interface]]

With `--requests` the cases are followed by COUNT requests one after another, the
way a browser loading the page and asking the admin would send them, half of them
on a connection each and half on connections that stay open. The admin on a Pi
serves its interface, so `--interface` makes `/` a route that must be answered
with the page; without it `/` must be answered with 404, as the admin on the
desktop does. Any answer other than the one the route has, and any connection
that breaks, counts as a failed request.

The exit status is the number of cases and requests that failed, at most 255.
"""

import argparse
import json
import socket
import sys
import threading
import time
import urllib.parse

CRLF = b"\r\n"
HEAD_END = CRLF + CRLF
SOCKET_SECONDS = 5.0
SESSION_COOKIE = "previously_session"
PASSWORD = "a good password"
SECOND_PASSWORD = "the second password"
LARGEST_BODY = 64 * 1024
UNREAD_BODY = 8 * 1024 * 1024
LONGEST_REQUEST_LINE = 2048
WRONG_ATTEMPTS = 10
# The admin's idle and head deadlines, `kIdleSeconds` and `kHeaderSeconds` in `interface/admin-frame/connection.hpp`, in
# seconds: `5` and `10`. They are what `--idle-seconds` and `--header-seconds` name by default.
IDLE_SECONDS = 5.0
HEADER_SECONDS = 10.0
# How much later than its deadline a connection may close, in seconds: `2`, or the deadline itself where that is shorter.
DEADLINE_SLACK_SECONDS = 2.0
# How much sooner than its deadline the client may see a connection close, in seconds: `1`, or half the deadline where
# that is shorter. The idle deadline runs from when the admin handed the answer to its socket, before the client read it.
DEADLINE_EARLY_SECONDS = 1.0
# The slots one source holds, `kConnectionsPerSource` in `interface/admin-frame/connection_table.hpp`, which this client sees only from outside.
CONNECTIONS_PER_SOURCE = 6
SETTLE_SECONDS = 0.3
SESSION_MAX_AGE = 30 * 24 * 60 * 60
PASSWORD_SMALLEST = 8
PASSWORD_LARGEST = 128
# The routes the requests of `--requests` go to in turn, and the status each is answered with; `/` is added with its status by `send_requests`.
REQUEST_ROUTES = (("/api/health", 200), ("/api/session", 200), ("/api/nothing", 404))
# The route of the interface's page, which only an admin that serves its interface answers with 200.
INTERFACE_PATH = "/"
# Every second request of `--requests` uses a connection that stays open; this many requests pass before it is opened again.
KEPT_CONNECTION_REQUESTS = 50
# How many failed requests `--requests` describes; the rest are only counted.
FAILURES_DESCRIBED = 5
# The routes that start, stop and restart the emulated NeXT.
KIOSK_ROUTES = ("/api/kiosk/start", "/api/kiosk/stop", "/api/kiosk/restart")
# How long the answer to a stop or a restart of the NeXT may take, in seconds: `330`. The admin answers either once
# NeXTSTEP has shut down, which on a Pi takes up to `kBootedAfterSeconds`, `180`, of waiting for a NeXT that may still
# be starting, and up to `kShutdownSeconds`, `120`, for the shutdown (`interface/admin-emulator/kiosk.hpp`), with `30`
# to spare. Every other answer gets SOCKET_SECONDS.
KIOSK_JOB_SECONDS = 180 + 120 + 30
# What a stop that worked says happened.
STOPPED_REASONS = ("guest.shut-itself-down", "emulator.was-not-running", "emulator.ended-because-blank")
# How every PNG begins, and the IEND chunk every whole one ends with.
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
PNG_END = b"\x00\x00\x00\x00IEND\xaeB`\x82"
# The routes about the board and what it is doing.
ACTIVITY_PATH = "/api/activity"
STREAM_PATH = "/api/activity/stream"
# The boards the interface draws a picture of.
BOARDS = ("pi4", "pi5", "cm4", "cm5")
# The causes the firmware reports for throttling, in the order of its bits.
THROTTLING_CAUSES = ("under-voltage", "frequency-capped", "throttled", "temperature-limit")
# The sound outputs the status names: a USB sound device, HDMI, the headphone jack, and none while nothing plays.
SOUND_OUTPUTS = ("usb", "hdmi", "jack", "none")
# How long a case waits for the next event of a stream: the longest gap between two events is half a second.
EVENT_SECONDS = 5.0
# The routes about the disks that change the machine, each of which reads a body of its own keys.
DISK_POSTS = ("/api/disk", "/api/disc", "/api/disc/eject", "/api/disk/backup", "/api/disk/restore")
# A system the admin knows nothing of, so the cases about the disks change nothing on a Pi.
NO_SUCH_SYSTEM = "nextstep-9.9"
# The systems `GET /api/setup` lists, the one a new machine boots, and what one needs on the card.
SYSTEMS = 6
DEFAULT_SYSTEM = "nextstep-3.3"
SYSTEM_ROOM_BYTES = 2512774400
# The NeXT's SCSI drives, numbered from 0, the first holding the disk the machine boots.
SLOTS = 7
# The members of the status the admin's page reads (`admin/interface/app/status.js` and `capabilities.js`), each under the page's name.
PAGE_STATUS_FIELDS = ("running", "held", "console_active", "uptime_seconds", "boot", "file", "ready", "capabilities")
# What an outcome of the disk and disc routes adds of the machine's status, and what one of the copies adds of the setup.
STATUS_FIELDS = ("model", "commit", "test_build") + PAGE_STATUS_FIELDS
# A name the status no longer answers: the board's uptime, which `boot` took the place of for telling a restart.
RETIRED_STATUS_FIELDS = ("uptime_secs",)
SETUP_FIELDS = ("systems", "default", "emulator", "needs", "room", "progress", "capabilities")
# What the page may offer, by the member of `capabilities` the status and the setup answer, in the order the admin writes them,
# with the method and the route each stands on (`interface/admin-frame/capabilities.hpp`): a capability is on exactly where the
# admin has its route, each as a boolean but `setup`, which is the list of jobs the route takes, empty without it.
CAPABILITY_ROUTES = (("terminal", "GET", "/api/terminal"), ("software", "GET", "/api/software"),
                     ("dimension_rom", "GET", "/api/dimension-rom"), ("setup", "POST", "/api/setup"))
# The one member of `capabilities` that is a list rather than a boolean.
CAPABILITY_LIST = "setup"
# What a case sends `POST /api/setup`, so an admin that has the route changes nothing: a job no helper knows.
NO_SUCH_JOB = {"do": "no-such-job"}
# The applications the tree of files holds under /Apps.
APPLICATIONS = 7
# The software catalog's routes: the listing and the save, the changes that read a body, and the cover.
SOFTWARE_PATH = "/api/software"
SOFTWARE_POSTS = (SOFTWARE_PATH, "/api/software/remove", "/api/software/restore")
SOFTWARE_COVER_PATH = "/api/software/cover"
# The lookup of an archive.org address and the download of an entry's CD image into the Discs folder.
SOFTWARE_LOOKUP_PATH = "/api/software/lookup"
SOFTWARE_DOWNLOAD_PATH = "/api/software/download"
# What the lookup is sent, which is no address, so it fetches nothing.
NOT_AN_ADDRESS = "not an address"
# The members of every answer that carries the catalog, in the order the admin writes them.
SOFTWARE_LISTING = ["booted", "groups", "systems", "entries", "removed", "download", "room"]
# Where the tree says a downloaded image stands.
DISCS_FOLDER = "/Discs/"
# The groups of the catalog, in the order it lists them (`kSoftwareGroups` in `interface/admin-software/software_catalog.hpp`).
SOFTWARE_GROUPS = ("developer", "tools", "applications", "games")
# The entry the catalog ships, which is listed or, where somebody removed it, among the removed.
SHIPPED_SOFTWARE = "nextstep-3.3-developer"
# An identifier the catalog has no entry for, so the cases about the catalog change nothing on a Pi.
NO_SUCH_SOFTWARE = "no-such-software"


class Failure(Exception):
    """A case whose expectation did not hold."""


def expect(condition, message):
    """Fails the case with a message unless the condition holds."""
    if not condition:
        raise Failure(message)


class Answer:
    """What the admin said to one request."""

    def __init__(self, status, fields, body):
        self.status = status
        self.fields = fields
        self.body = body

    def field(self, name):
        """The value of a header field, or None. Names compare in lower case."""
        return self.fields.get(name.lower())

    def json(self):
        """The body read as JSON."""
        return json.loads(self.body)

    def reason(self):
        """The reason of a refusal, or None where the body names none."""
        return self.json().get("reason")

    def closes(self):
        """Whether the answer says the connection ends after it."""
        return (self.field("connection") or "").lower() == "close"

    def session(self):
        """The session the answer hands out, or None where it sets none or ends one."""
        cookie = self.field("set-cookie")
        if not cookie or cookie.startswith(SESSION_COOKIE + "=;"):
            return None
        return cookie.split(";")[0].split("=", 1)[1] or None


class Wire:
    """One connection to the admin, with the bytes it has read and not used yet, which waits SECONDS for each read,
    SOCKET_SECONDS where it is given none."""

    def __init__(self, base, seconds=None):
        parsed = urllib.parse.urlparse(base)
        self.netloc = parsed.netloc
        self.seconds = seconds or SOCKET_SECONDS
        self.socket = socket.create_connection((parsed.hostname, parsed.port), timeout=self.seconds)
        self.pending = b""

    def close(self):
        """Closes the connection."""
        self.socket.close()

    def send(self, data):
        """Sends bytes as they are."""
        self.socket.sendall(data)

    def fill(self, timeout=None):
        """Reads more bytes, waiting TIMEOUT for them, the connection's own wait where it is None; returns False at the
        end of the connection."""
        self.socket.settimeout(timeout or self.seconds)
        try:
            chunk = self.socket.recv(65536)
        except ConnectionResetError:
            return False
        self.pending += chunk
        return bool(chunk)

    def read_answer(self):
        """Reads one answer: its head, and as many body bytes as it says."""
        while HEAD_END not in self.pending:
            expect(self.fill(), "the connection ended before an answer's head was complete")
        head, _, self.pending = self.pending.partition(HEAD_END)
        lines = head.decode("iso-8859-1").split("\r\n")
        status = int(lines[0].split(" ")[1])
        fields = {}
        for line in lines[1:]:
            name, _, value = line.partition(":")
            fields[name.strip().lower()] = value.strip()
        length = int(fields.get("content-length", "0"))
        while len(self.pending) < length:
            expect(self.fill(), "the connection ended inside an answer's body")
        body, self.pending = self.pending[:length], self.pending[length:]
        return Answer(status, fields, body)

    def ended(self, timeout=SOCKET_SECONDS):
        """Whether the admin closes the connection within the time, with nothing left to read."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if not self.fill(max(deadline - time.monotonic(), 0.01)):
                return True
        return False


def build(method, path, host, fields=(), body=None, version="HTTP/1.1"):
    """The bytes of a request."""
    lines = ["%s %s %s" % (method, path, version), "Host: %s" % host]
    lines.extend("%s: %s" % field for field in fields)
    if body is not None:
        lines.append("Content-Length: %d" % len(body))
    return ("\r\n".join(lines)).encode("iso-8859-1") + HEAD_END + (body or b"")


class Machine:
    """What the cases share: where the admin is, the claim code it shows, its idle and head deadlines, and the password the cases chose for it."""

    def __init__(self, base, claim_code="", idle_seconds=IDLE_SECONDS, header_seconds=HEADER_SECONDS):
        self.base = base
        self.claim_code = claim_code
        self.idle_seconds = idle_seconds
        self.header_seconds = header_seconds
        self.netloc = urllib.parse.urlparse(base).netloc
        self.session = None

    def call(self, method, path, *, wire=None, host=None, origin=True, session=None, body=None, fields=(), seconds=None):
        """One request and its answer. A POST says it comes from the page it is addressed to unless `origin` says otherwise.

        `origin` is True for the admin's own page, False for none, or the text to send.
        `body` is a dict, sent as JSON, or bytes, sent as they are.
        `seconds` is how long a connection of the call's own waits for each read, SOCKET_SECONDS where it is None.
        """
        host = host or self.netloc
        sent = list(fields)
        if method == "POST" and origin:
            sent.append(("Origin", "http://" + host if origin is True else origin))
        if session:
            sent.append(("Cookie", "%s=%s" % (SESSION_COOKIE, session)))
        if isinstance(body, dict):
            sent.append(("Content-Type", "application/json"))
            body = json.dumps(body).encode("utf-8")
        own = wire is None
        wire = wire or Wire(self.base, seconds)
        try:
            wire.send(build(method, path, host, sent, body))
            return wire.read_answer()
        finally:
            if own:
                wire.close()

    def sign_in(self, password=PASSWORD):
        """The answer to signing in with a password."""
        return self.call("POST", "/api/session", body={"password": password})


def refused(answer, status, reason):
    """Fails unless the answer is a refusal with this status and reason."""
    expect(answer.status == status, "status %d, expected %d (%s)" % (answer.status, status, answer.body))
    expect(answer.reason() == reason, "reason %r, expected %r" % (answer.reason(), reason))
    expect(answer.json().get("ok") is False, "a refusal says ok false")


# -- reading costs no password ------------------------------------------------


def case_health_says_whether_the_configuration_can_be_read(machine):
    answer = machine.call("GET", "/api/health")
    expect(answer.status == 200, "status %d" % answer.status)
    expect(answer.field("content-type") == "application/json; charset=utf-8", "content type %r" % answer.field("content-type"))
    expect(answer.field("cache-control") == "no-store", "cache control %r" % answer.field("cache-control"))
    expect(answer.field("x-content-type-options") == "nosniff", "no nosniff")
    health = answer.json()
    expect(isinstance(health["version"], str) and health["version"], "no version")
    expect(isinstance(health["config_path"], str), "no config_path")
    expect(isinstance(health["config_readable"], bool), "no config_readable")


def case_a_query_is_ignored_and_an_unknown_route_is_not_found(machine):
    expect(machine.call("GET", "/api/health?x=1").status == 200, "a query changes the route")
    refused(machine.call("GET", "/api/nothing"), 404, "request.not-found")


def case_a_machine_without_a_password_says_so(machine):
    session = machine.call("GET", "/api/session").json()
    expect(session["claimed"] is False, "claimed")
    expect(session["locked"] is False, "locked")
    expect(session["signed_in"] is False, "signed in")
    expect(session["smallest"] == PASSWORD_SMALLEST, "smallest %r" % session["smallest"])
    expect(session["largest"] == PASSWORD_LARGEST, "largest %r" % session["largest"])


# -- the board's state, which is read without a password ----------------------
#
# The values differ between a Raspberry Pi and the desktop simulator, whose board is fixed, so the cases check what each
# member is and not what it says. A reading the board cannot take is null.


def whole(value):
    """Whether a JSON value is a whole number (a boolean is none)."""
    return isinstance(value, int) and not isinstance(value, bool)


def number(value):
    """Whether a JSON value is a number (a boolean is none)."""
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def text(value):
    """Whether a JSON value is a text."""
    return isinstance(value, str)


def boolean(value):
    """Whether a JSON value is true or false."""
    return isinstance(value, bool)


def texts(value):
    """Whether a JSON value is a list of texts, empty included."""
    return isinstance(value, list) and all(text(item) for item in value)


def null_or(check, value):
    """Whether a JSON value is null or passes the check."""
    return value is None or check(value)


def expect_members(value, members, what):
    """Fails unless the value is an object with exactly these members, in this order, each of the kind its check says.

    MEMBERS is a sequence of (name, check) pairs.
    """
    expect(isinstance(value, dict), "%s is no object: %r" % (what, value))
    expect(list(value) == [name for name, _ in members], "%s has the members %s" % (what, list(value)))
    for name, check in members:
        expect(check(value[name]), "%s.%s is %r" % (what, name, value[name]))


def whole_numbers(count):
    """A check for a list of COUNT whole numbers."""
    return lambda value: isinstance(value, list) and len(value) == count and all(whole(item) for item in value)


def causes(value):
    """Whether a JSON value is a list of the names of the causes the firmware reports."""
    return isinstance(value, list) and all(item in THROTTLING_CAUSES for item in value)


def expect_memory(memory):
    """Fails unless a memory reading is null or the total and what is available."""
    if memory is not None:
        expect_members(memory, (("total_mb", whole), ("available_mb", whole)), "memory")
        expect(memory["available_mb"] <= memory["total_mb"], "more memory available than there is: %s" % memory)


def expect_rest(rest):
    """Fails unless a reading is what Activity Monitor draws but the cores."""
    expect_members(rest, (("model", lambda v: null_or(text, v)), ("board", lambda v: v is None or v in BOARDS), ("load", lambda v: True),
                          ("memory", lambda v: True), ("emulator", lambda v: True)), "the rest")
    if rest["load"] is not None:
        expect_members(rest["load"], (("one", number), ("five", number), ("fifteen", number), ("cores", whole)), "load")
    expect_memory(rest["memory"])
    if rest["emulator"] is not None:
        expect_members(rest["emulator"], (("cpu_percent", lambda v: null_or(number, v)), ("memory_mb", lambda v: null_or(whole, v)), ("uptime_seconds", whole)), "emulator")


def expect_cores(cores):
    """Fails unless a reading of the cores is null or a share in per cent for each core."""
    expect(cores is None or (isinstance(cores, list) and all(number(share) and 0 <= share <= 100 for share in cores)), "cores %r" % (cores,))


def case_the_pi_says_how_the_board_is_doing(machine):
    answer = machine.call("GET", "/api/pi")
    expect(answer.status == 200, "status %d" % answer.status)
    expect(answer.field("cache-control") == "no-store", "cache control %r" % answer.field("cache-control"))
    pi = answer.json()
    expect_members(pi, (("product", text), ("version", text), ("model", lambda v: null_or(text, v)), ("board", lambda v: v is None or v in BOARDS), ("uptime_seconds", whole),
                        ("temperature_c", lambda v: null_or(number, v)), ("temperature_limit_c", whole), ("throttling", lambda v: True),
                        ("supply_v", lambda v: null_or(number, v)), ("emulator", lambda v: True), ("crashes", lambda v: v is None), ("sound", lambda v: True), ("disk", lambda v: True),
                        ("memory", lambda v: True)), "the board")
    if pi["sound"] is not None:
        expect_members(pi["sound"], (("output", lambda v: v in SOUND_OUTPUTS), ("name", text)), "sound")
        expect((pi["sound"]["output"] == "none") == (pi["sound"]["name"] == ""), "sound %r: none has no name, and an output that plays has one" % pi["sound"])
    if pi["throttling"] is not None:
        expect_members(pi["throttling"], (("raw", whole), ("now", causes), ("since_boot", causes)), "throttling")
    if pi["emulator"] is not None:
        expect_members(pi["emulator"], (("uptime_seconds", whole), ("cpu_percent", number), ("memory_mb", lambda v: null_or(whole, v))), "emulator")
    if pi["disk"] is not None:
        expect_members(pi["disk"], (("free_mb", whole), ("total_mb", whole), ("used_percent", whole)), "disk")
        expect(0 <= pi["disk"]["used_percent"] <= 100, "used percent %d" % pi["disk"]["used_percent"])
    expect_memory(pi["memory"])


def case_the_notifications_are_a_list_of_alerts(machine):
    answer = machine.call("GET", "/api/notifications")
    expect(answer.status == 200, "status %d" % answer.status)
    notifications = answer.json()
    expect(list(notifications) == ["notifications"] and isinstance(notifications["notifications"], list), "body %s" % answer.body)
    for notification in notifications["notifications"]:
        expect_members(notification, (("name", text), ("level", lambda v: v == "alert"), ("reading", lambda v: v == ""), ("values", lambda v: isinstance(v, dict) and all(whole(item) for item in v.values()))),
                       "notification")


def case_activity_monitor_is_given_everything_it_draws(machine):
    answer = machine.call("GET", ACTIVITY_PATH)
    expect(answer.status == 200, "status %d" % answer.status)
    reading = answer.json()
    expect(list(reading)[-1:] == ["cores"], "the cores are not the last member: %s" % list(reading))
    expect_cores(reading.pop("cores"))
    expect_rest(reading)


def read_event(wire):
    """The next event a stream sends, as (kind, data). The line that sets the browser's wait has no kind and is skipped."""
    deadline = time.monotonic() + EVENT_SECONDS
    while True:
        while b"\n\n" in wire.pending:
            block, _, wire.pending = wire.pending.partition(b"\n\n")
            fields = dict(line.split(": ", 1) for line in block.decode("utf-8").split("\n"))
            if "event" in fields:
                return fields["event"], json.loads(fields["data"])
        try:
            ended = not wire.fill(max(deadline - time.monotonic(), 0.01))
        except socket.timeout:
            raise Failure("no event within %.0f seconds" % EVENT_SECONDS)
        expect(not ended, "the stream ended before an event")


def open_stream(machine, fields=()):
    """Opens a stream. Returns the connection and the answer's head."""
    wire = Wire(machine.base)
    try:
        wire.send(build("GET", STREAM_PATH, machine.netloc, fields))
        return wire, wire.read_answer()
    except BaseException:
        wire.close()
        raise


def case_the_activity_stream_sends_the_rest_and_then_the_cores(machine):
    wire, head = open_stream(machine)
    try:
        expect(head.status == 200, "status %d" % head.status)
        expect((head.field("content-type") or "").startswith("text/event-stream"), "content type %r" % head.field("content-type"))
        expect(head.field("content-length") is None and head.closes(), "a stream has no length and ends with its connection")
        kinds = []
        for _ in range(3):
            kind, data = read_event(wire)
            kinds.append(kind)
            if kind == "rest":
                expect_rest(data)
            else:
                expect(list(data) == ["cores"], "the cores event is %s" % data)
                expect_cores(data["cores"])
        expect(kinds == ["rest", "cores", "cores"], "the events came as %s" % kinds)
    finally:
        wire.close()
    expect(machine.call("GET", "/api/health").status == 200, "the admin does not answer once a stream is closed")


def case_the_activity_stream_is_for_the_machines_own_page(machine):
    refused(machine.call("GET", STREAM_PATH, fields=(("Origin", "http://somewhere.else"),)), 403, "request.another-origin")
    refused(machine.call("GET", STREAM_PATH, host="somewhere.else"), 421, "request.another-host")
    wire, head = open_stream(machine, (("Origin", "http://" + machine.netloc),))
    wire.close()
    expect(head.status == 200, "the machine's own page is refused: status %d" % head.status)


# -- where a request says it comes from -------------------------------------


def case_a_request_for_another_host_is_misdirected(machine):
    refused(machine.call("GET", "/api/health", host="somewhere.else"), 421, "request.another-host")


def case_a_post_from_another_page_or_from_none_is_refused(machine):
    refused(machine.call("POST", "/api/anything", origin="http://somewhere.else"), 403, "request.another-origin")
    refused(machine.call("POST", "/api/anything", origin=False), 403, "request.another-origin")


def case_the_host_and_the_origin_compare_in_any_case(machine):
    port = urllib.parse.urlparse(machine.base).port
    answer = machine.call("POST", "/api/anything", host="LOCALHOST:%d" % port, origin="http://localhost:%d" % port)
    refused(answer, 403, "password.required")


# -- changing anything needs a session --------------------------------------


def case_changing_anything_without_a_session_is_refused(machine):
    refused(machine.call("POST", "/api/anything"), 403, "password.required")
    refused(machine.call("POST", "/api/anything", session="not a session"), 403, "password.required")


def case_a_machine_with_no_password_refuses_every_sign_in_alike(machine):
    refused(machine.sign_in("anything at all"), 403, "password.refused")


# -- choosing the password --------------------------------------------------


def case_a_claim_without_the_code_on_the_screen_is_refused(machine):
    refused(machine.call("POST", "/api/password", body={"password": PASSWORD}), 403, "claim.code-refused")
    wrong = machine.claim_code[:-1] + ("1" if machine.claim_code.endswith("0") else "0")
    refused(machine.call("POST", "/api/password", body={"password": PASSWORD, "code": wrong}), 403, "claim.code-refused")
    expect(machine.call("GET", "/api/session").json()["claimed"] is False, "a claim without the code claimed the machine")


def case_a_password_that_is_not_one_is_refused(machine):
    for password in ("", "short", None):
        refused(machine.call("POST", "/api/password", body={"password": password, "code": machine.claim_code}), 400, "password.not-acceptable")
    refused(machine.call("POST", "/api/password", body=b"not json"), 400, "request.unreadable")
    refused(machine.call("POST", "/api/password", body={"password": PASSWORD, "code": machine.claim_code, "more": 1}), 400, "request.unreadable")
    expect(machine.call("GET", "/api/session").json()["claimed"] is False, "a refused password claimed the machine")


def case_an_unclaimed_machine_takes_a_password_with_the_code_on_its_screen(machine):
    answer = machine.call("POST", "/api/password", body={"password": PASSWORD, "code": machine.claim_code})
    expect(answer.status == 200 and answer.json() == {"ok": True}, "status %d, %s" % (answer.status, answer.body))
    machine.session = answer.session()
    expect(machine.session, "no session was handed out")
    cookie = answer.field("set-cookie")
    for attribute in ("Path=/", "Max-Age=%d" % SESSION_MAX_AGE, "HttpOnly", "SameSite=Strict"):
        expect(attribute in cookie, "the cookie lacks %s: %s" % (attribute, cookie))
    expect("Secure" not in cookie, "the cookie is Secure, which a plain HTTP page never sends")
    session = machine.call("GET", "/api/session", session=machine.session).json()
    expect(session["claimed"] is True and session["signed_in"] is True, "not claimed and signed in: %s" % session)


def case_a_claimed_machine_takes_a_password_only_from_a_signed_in_browser(machine):
    refused(machine.call("POST", "/api/password", body={"password": "somebody else's idea"}), 403, "password.required")
    expect(machine.sign_in().status == 200, "the password changed")


def case_a_session_gets_past_the_check(machine):
    refused(machine.call("POST", "/api/anything", session=machine.session), 404, "request.not-found")


# -- the machine's configuration ------------------------------------------------


def case_the_configuration_routes_answer_and_change_nothing(machine):
    """Reads and refusals only, so the case leaves a Pi's card as it found it."""
    refused(machine.call("GET", "/api/files"), 403, "password.required")
    files = machine.call("GET", "/api/files", session=machine.session)
    expect(files.status == 200 and files.field("content-type") == "application/json; charset=utf-8", "status %d, type %r" % (files.status, files.field("content-type")))
    shelf = next(entry for entry in files.json()["entries"] if entry["name"] == "Machines")
    system = shelf["entries"][0]
    expect(system["path"] == "/Machines/System" and len(system["entries"]) == 11, "System is not the eleven: %s" % system["path"])
    expect(system["entries"][0]["kind"] == "machine" and system["entries"][0]["id"] == "next-computer", "the first machine is %s" % system["entries"][0].get("id"))
    settled = machine.call("GET", "/api/machine/settled?kind=1&banks=16%2C4%2C0%2C0", session=machine.session)
    expect(settled.status == 200 and settled.json()["configuration"]["banks"] == [16, 4, 0, 0], "banks %s" % settled.body)
    status = machine.call("GET", "/api/status", session=machine.session).json()
    expect("configuration" in status and (status["configuration"] is None) == ("error" in status), "status %s" % status)
    refused(machine.call("POST", "/api/machine", session=machine.session, body=b"not json"), 400, "request.unreadable")
    unknown = machine.call("POST", "/api/machine", session=machine.session, body={"machine": "no-such-machine"})
    refused(unknown, 409, "machine.no-such")
    expect(unknown.json()["asked"] == "no-such-machine", "asked %r" % unknown.json().get("asked"))


# -- the software catalog -------------------------------------------------------
#
# Reads and refusals only: every change names an entry the catalog does not have or is no entry, so on a Pi the cases
# leave the catalog's file and its covers as they found them.


def case_the_software_catalog_needs_a_session(machine):
    for path in (SOFTWARE_PATH, SOFTWARE_COVER_PATH + "?entry=" + SHIPPED_SOFTWARE):
        refused(machine.call("GET", path), 403, "password.required")
    for path in SOFTWARE_POSTS + (SOFTWARE_LOOKUP_PATH, SOFTWARE_DOWNLOAD_PATH):
        refused(machine.call("POST", path, body={}), 403, "password.required")


def case_the_software_catalog_is_listed(machine):
    answer = machine.call("GET", SOFTWARE_PATH, session=machine.session)
    expect(answer.status == 200 and answer.field("content-type") == "application/json; charset=utf-8", "status %d, type %r" % (answer.status, answer.field("content-type")))
    expect(answer.field("cache-control") == "no-store", "cache control %r" % answer.field("cache-control"))
    catalog = answer.json()
    expect(list(catalog) == SOFTWARE_LISTING, "the catalog has the members %s" % list(catalog))
    expect(null_or(lambda download: isinstance(download, dict), catalog["download"]), "download %r" % (catalog["download"],))
    expect(null_or(whole, catalog["room"]), "room %r" % (catalog["room"],))
    expect(null_or(text, catalog["booted"]), "booted %r" % (catalog["booted"],))
    expect([group["identifier"] for group in catalog["groups"]] == list(SOFTWARE_GROUPS), "groups %r" % catalog["groups"])
    expect(len(catalog["systems"]) == SYSTEMS, "systems %r" % catalog["systems"])
    entries = catalog["entries"] + catalog["removed"]
    expect(any(entry["identifier"] == SHIPPED_SOFTWARE for entry in entries), "the shipped entry is neither listed nor removed")
    for entry in catalog["entries"]:
        expect(entry["origin"] in ("shipped", "added") and entry["group"] in SOFTWARE_GROUPS and boolean(entry["downloaded"]), "entry %r" % entry)
        expect(entry["picture"] is None or entry["picture"].startswith(SOFTWARE_COVER_PATH + "?entry=" + entry["identifier"] + "&v="), "picture %r" % entry["picture"])


def case_a_change_to_the_software_catalog_that_cannot_be_is_refused(machine):
    for path in SOFTWARE_POSTS:
        refused(machine.call("POST", path, session=machine.session, body=b"not json"), 400, "request.unreadable")
    unread = machine.call("POST", SOFTWARE_PATH, session=machine.session, body={"entry": {"name": "No such software"}})
    readable = unread.json().get("reason") != "software.not-readable"
    if readable:
        refused(unread, 409, "software.not-an-entry")
    for path, reason in (("/api/software/remove", "software.no-such"), ("/api/software/restore", "software.not-shipped")):
        answer = machine.call("POST", path, session=machine.session, body={"entry": NO_SUCH_SOFTWARE})
        refused(answer, 409, reason if readable else "software.not-readable")
        if readable:
            expect(answer.json()["asked"] == NO_SUCH_SOFTWARE, "asked %r" % answer.json().get("asked"))
        expect(all(member in answer.json() for member in SOFTWARE_LISTING), "the catalog does not ride along: %s" % answer.body)


def case_a_lookup_of_no_address_fetches_nothing(machine):
    refused(machine.call("POST", SOFTWARE_LOOKUP_PATH, session=machine.session, body=b"not json"), 400, "request.unreadable")
    refused(machine.call("POST", SOFTWARE_LOOKUP_PATH, session=machine.session, body={"address": NOT_AN_ADDRESS}), 409, "lookup.not-an-address")


def case_a_download_of_no_entry_is_refused(machine):
    refused(machine.call("POST", SOFTWARE_DOWNLOAD_PATH, session=machine.session, body=b"not json"), 400, "request.unreadable")
    answer = machine.call("POST", SOFTWARE_DOWNLOAD_PATH, session=machine.session, body={"entry": NO_SUCH_SOFTWARE})
    refused(answer, 409, "download.no-such-entry")
    expect(all(member in answer.json() for member in SOFTWARE_LISTING), "the catalog does not ride along: %s" % answer.body)


def case_a_cover_of_no_entry_is_not_found(machine):
    for query in ("", "?entry=" + NO_SUCH_SOFTWARE, "?entry=..%2Fpreviously.password"):
        refused(machine.call("GET", SOFTWARE_COVER_PATH + query, session=machine.session), 404, "request.not-found")


def case_the_software_folder_follows_the_machines(machine):
    tree = machine.call("GET", "/api/files", session=machine.session).json()
    names = [entry["name"] for entry in tree["entries"]]
    if "Software" not in names:
        return
    expect(names.index("Software") == names.index("Machines") + 1, "Software does not follow Machines: %s" % names)
    software = tree["entries"][names.index("Software")]
    expect((software["path"], software["kind"]) == ("/Software", "folder") and software["entries"], "the Software folder is %r" % software)
    for group in software["entries"]:
        expect(group["kind"] == "folder" and group["path"] == "/Software/" + group["name"], "group %r" % group)
        for entry in group["entries"]:
            expect(entry["kind"] == "software" and entry["path"] == group["path"] + "/" + entry["id"] and entry["icon"] in ("cdrom", "defaultIcon"), "entry %r" % entry)
            expect(entry["package"]["identifier"] == entry["id"] and entry["bytes"] == entry["package"]["size"], "package %r" % entry["package"])
            expect(null_or(lambda disc: disc.startswith(DISCS_FOLDER), entry["disc"]), "disc %r" % (entry["disc"],))


# -- signing in and out ---------------------------------------------------------


def case_a_wrong_password_opens_nothing(machine):
    answer = machine.sign_in("not the password")
    refused(answer, 403, "password.refused")
    expect(answer.session() is None and answer.field("set-cookie") is None, "a cookie came with a refusal")


def case_the_right_password_opens_a_session(machine):
    answer = machine.sign_in()
    expect(answer.status == 200, "status %d" % answer.status)
    expect(answer.session() and answer.session() != machine.session, "no new session")
    session = machine.call("GET", "/api/session", session=answer.session()).json()
    expect(session["signed_in"] is True, "not signed in")


def case_a_new_password_signs_every_other_browser_out(machine):
    other = machine.sign_in().session()
    answer = machine.call("POST", "/api/password", session=machine.session, body={"password": SECOND_PASSWORD})
    expect(answer.status == 200, "status %d" % answer.status)
    fresh = answer.session()
    expect(machine.call("GET", "/api/session", session=other).json()["signed_in"] is False, "another browser stays signed in")
    expect(machine.call("GET", "/api/session", session=machine.session).json()["signed_in"] is False, "the old session stays")
    expect(machine.call("GET", "/api/session", session=fresh).json()["signed_in"] is True, "the new one is not signed in")
    machine.session = fresh
    refused(machine.sign_in(PASSWORD), 403, "password.refused")
    expect(machine.sign_in(SECOND_PASSWORD).status == 200, "the new password does not open")


def case_signing_out_ends_that_session(machine):
    session = machine.sign_in(SECOND_PASSWORD).session()
    answer = machine.call("POST", "/api/session/end", session=session)
    expect(answer.status == 200 and answer.json() == {"ok": True}, "status %d" % answer.status)
    expect(answer.field("set-cookie").startswith("%s=; Path=/; Max-Age=0" % SESSION_COOKIE), "cookie %r" % answer.field("set-cookie"))
    expect(machine.call("GET", "/api/session", session=session).json()["signed_in"] is False, "still signed in")


# -- the emulated NeXT ------------------------------------------------------


def case_the_next_and_its_pictures_need_a_session(machine):
    for path in ("/api/screen", "/api/picture?name=a.png"):
        refused(machine.call("GET", path), 403, "password.required")
    for path in KIOSK_ROUTES + ("/api/picture/delete",):
        refused(machine.call("POST", path), 403, "password.required")
        refused(machine.call("POST", path, session=machine.session, origin="http://somewhere.else"), 403, "request.another-origin")


def case_the_status_says_whether_the_next_runs(machine):
    status = machine.call("GET", "/api/status", session=machine.session).json()
    for key in ("running", "held", "console_active"):
        expect(isinstance(status.get(key), bool), "%s is %r" % (key, status.get(key)))
    uptime = status.get("uptime_seconds")
    expect(uptime is None if not status["running"] else isinstance(uptime, int) and uptime >= 0, "uptime_seconds %r while running is %r" % (uptime, status["running"]))


def case_the_status_answers_every_field_the_page_reads(machine):
    status = machine.call("GET", "/api/status", session=machine.session).json()
    expect(all(field in status for field in PAGE_STATUS_FIELDS), "the page misses %s" % [field for field in PAGE_STATUS_FIELDS if field not in status])
    expect(not any(field in status for field in RETIRED_STATUS_FIELDS), "the status still answers %s" % [field for field in RETIRED_STATUS_FIELDS if field in status])
    expect(null_or(text, status["boot"]), "boot %r" % (status["boot"],))
    again = machine.call("GET", "/api/status", session=machine.session).json()
    expect(again["boot"] == status["boot"], "the boot changed from %r to %r without a restart" % (status["boot"], again["boot"]))
    expect_members(status["file"], (("changed_at", lambda v: null_or(number, v)), ("newer_than_the_machine", lambda v: null_or(boolean, v)),
                                    ("written_by_us", lambda v: null_or(boolean, v))), "the file")
    ready = status["ready"]
    expect_members(ready, (("emulator", boolean), ("system", boolean), ("configuration", boolean), ("set_up", boolean)), "the readiness")
    expect(ready["set_up"] == (ready["emulator"] and ready["system"] and ready["configuration"]), "set_up %r is not all three of %r" % (ready["set_up"], ready))
    expect(ready["configuration"] == (status["configuration"] is not None), "configuration %r while the status has %r" % (ready["configuration"], status["configuration"]))


def case_the_capabilities_are_the_routes_the_admin_has(machine):
    """The page offers the Terminal and each of the Installer's requests by what these say, so each says whether its route answers."""
    status = machine.call("GET", "/api/status", session=machine.session).json()
    setup = machine.call("GET", "/api/setup", session=machine.session).json()
    expect_members(status["capabilities"],
                   tuple((name, texts if name == CAPABILITY_LIST else boolean) for name, _, _ in CAPABILITY_ROUTES),
                   "the status's capabilities")
    expect(setup["capabilities"] == status["capabilities"], "the setup says %r where the status says %r" % (setup["capabilities"], status["capabilities"]))
    for name, method, path in CAPABILITY_ROUTES:
        answer = machine.call(method, path, session=machine.session, body=NO_SUCH_JOB if method == "POST" else None)
        has = answer.status != 404
        expect(bool(status["capabilities"][name]) is has, "%s is %r while %s %s answers %d" % (name, status["capabilities"][name], method, path, answer.status))
        if method == "POST" and has:
            refused(answer, 409, "setup.no-such-job")


def case_a_picture_of_the_screen_is_a_png_that_is_kept(machine):
    running = machine.call("GET", "/api/status", session=machine.session).json()["running"]
    answer = machine.call("GET", "/api/screen", session=machine.session)
    if not running:
        refused(answer, 503, "screen.not-running")
        return
    expect(answer.status == 200, "status %d (%s)" % (answer.status, answer.body[:80]))
    expect(answer.field("content-type") == "image/png", "content type %r" % answer.field("content-type"))
    expect(answer.field("cache-control") == "no-store", "cache control %r" % answer.field("cache-control"))
    expect(answer.body.startswith(PNG_SIGNATURE) and answer.body.endswith(PNG_END), "the body is no whole PNG")
    kept = answer.field("x-previously-kept")
    expect(kept and kept.startswith("Screen ") and kept.endswith(".png"), "kept as %r" % kept)
    served = machine.call("GET", "/api/picture?name=" + urllib.parse.quote(kept), session=machine.session)
    expect(served.status == 200 and served.field("content-type") == "image/png" and served.body == answer.body, "the kept picture is not the one sent")
    deleted = machine.call("POST", "/api/picture/delete", session=machine.session, body={"name": kept})
    expect(deleted.status == 200 and deleted.json() == {"ok": True}, "status %d, %s" % (deleted.status, deleted.body))
    refused(machine.call("POST", "/api/picture/delete", session=machine.session, body={"name": kept}), 404, "picture.no-such")
    refused(machine.call("GET", "/api/picture?name=" + urllib.parse.quote(kept), session=machine.session), 404, "picture.no-such")


def case_nothing_outside_the_pictures_is_served_or_deleted(machine):
    for asked in ("../../../etc/passwd", "..%2f..%2fpassword", "/etc/passwd", "", "nothing-of-that-name.png", "previously.password"):
        refused(machine.call("GET", "/api/picture?name=" + urllib.parse.quote(asked), session=machine.session), 404, "picture.no-such")
        refused(machine.call("POST", "/api/picture/delete", session=machine.session, body={"name": asked}), 404, "picture.no-such")
    refused(machine.call("GET", "/api/picture", session=machine.session), 404, "picture.no-such")
    refused(machine.call("POST", "/api/picture/delete", session=machine.session, body=b"not json"), 400, "request.unreadable")


def case_starting_a_next_that_runs_says_so(machine):
    if not machine.call("GET", "/api/status", session=machine.session).json()["running"]:
        return
    answer = machine.call("POST", "/api/kiosk/start", session=machine.session)
    expect(answer.status == 200, "status %d (%s)" % (answer.status, answer.body))
    started = answer.json()
    expect(started["ok"] is True and started["reason"] == "emulator.already-running", "answered %s" % started)
    expect(started["running"] is True and "model" in started, "the status does not ride along: %s" % started)


def case_stopping_starting_and_restarting_the_next(machine):
    stopped = machine.call("POST", "/api/kiosk/stop", session=machine.session, seconds=KIOSK_JOB_SECONDS)
    expect(stopped.status == 200, "the stop is %d (%s)" % (stopped.status, stopped.body))
    told = stopped.json()
    expect(told["ok"] is True and told["reason"] in STOPPED_REASONS, "the stop answered %s" % told)
    expect(told["running"] is False and told["held"] is True and told["uptime_seconds"] is None, "after the stop: %s" % told)
    refused(machine.call("GET", "/api/screen", session=machine.session), 503, "screen.not-running")
    started = machine.call("POST", "/api/kiosk/start", session=machine.session).json()
    expect(started["ok"] is True and started["reason"] == "emulator.on-its-way-back" and started["held"] is False, "the start answered %s" % started)
    restarted = machine.call("POST", "/api/kiosk/restart", session=machine.session, seconds=KIOSK_JOB_SECONDS)
    expect(restarted.status == 200 and restarted.json()["reason"] == "emulator.on-its-way-back", "the restart is %d (%s)" % (restarted.status, restarted.body))


# -- what a connection does -------------------------------------------------


def case_an_answer_leaves_no_body_behind_for_the_next_request(machine):
    for path, session, origin, status in (("/api/machine", None, True, 403),
                                          ("/api/machine", machine.session, "http://somewhere.else", 403),
                                          ("/api/anything", machine.session, True, 404)):
        wire = Wire(machine.base)
        try:
            first = machine.call("POST", path, wire=wire, session=session, origin=origin, body={"machine": "nextcube-turbo-dimension"})
            second = machine.call("GET", "/api/health", wire=wire)
        finally:
            wire.close()
        expect(first.status == status, "status %d, expected %d" % (first.status, status))
        expect(second.status == 200, "the next request on the connection got %d" % second.status)


def case_requests_sent_together_are_answered_one_after_another(machine):
    wire = Wire(machine.base)
    try:
        wire.send(build("GET", "/api/health", machine.netloc) + build("GET", "/api/session", machine.netloc) + build("GET", "/api/nothing", machine.netloc))
        statuses = [wire.read_answer().status for _ in range(3)]
    finally:
        wire.close()
    expect(statuses == [200, 200, 404], "statuses %s" % statuses)


def case_a_head_that_arrives_in_pieces_is_answered(machine):
    wire = Wire(machine.base)
    try:
        request = build("GET", "/api/health", machine.netloc)
        for index in range(0, len(request), 7):
            wire.send(request[index:index + 7])
            time.sleep(0.01)
        expect(wire.read_answer().status == 200, "not answered")
    finally:
        wire.close()


def case_a_body_that_is_not_read_closes_the_connection(machine):
    for length, status, reason in ((str(LARGEST_BODY + 1), 413, "request.too-large"), ("-1", 400, "request.unreadable"), ("many", 400, "request.unreadable")):
        wire = Wire(machine.base)
        try:
            head = "POST /api/machine HTTP/1.1\r\nHost: %s\r\nOrigin: http://%s\r\nCookie: %s=%s\r\nContent-Length: %s\r\n\r\n" % (
                machine.netloc, machine.netloc, SESSION_COOKIE, machine.session, length)
            wire.send(head.encode("ascii"))
            answer = wire.read_answer()
            refused(answer, status, reason)
            expect(answer.closes(), "no Connection: close for Content-Length %s" % length)
            expect(wire.ended(), "the connection stays open for Content-Length %s" % length)
        finally:
            wire.close()


def case_an_answer_to_a_body_that_was_not_read_still_arrives(machine):
    """The sender goes on while the admin answers and closes, which is when a close that leaves bytes unread resets the connection and takes the answer with it."""
    wire = Wire(machine.base)
    head = build("POST", "/api/machine", machine.netloc, [("Origin", "http://" + machine.netloc), ("Cookie", "%s=%s" % (SESSION_COOKIE, machine.session))])
    head = head.replace(b"Host:", b"Content-Length: %d\r\nHost:" % UNREAD_BODY, 1)

    def send_body():
        try:
            wire.send(head + b"x" * UNREAD_BODY)
        except OSError:
            pass  # the admin closed the connection, which is what happens to a body nobody reads

    sender = threading.Thread(target=send_body)
    sender.start()
    try:
        refused(wire.read_answer(), 413, "request.too-large")
    finally:
        # The sender ends once its body is out or the admin has closed. A socket closed under a send that waits on it
        # does not wake that send on macOS, which then waits out SOCKET_SECONDS, so the socket is closed after it.
        sender.join()
        wire.close()


def case_a_connection_that_is_asked_to_close_closes(machine):
    for request in (build("GET", "/api/health", machine.netloc, version="HTTP/1.0"), build("GET", "/api/health", machine.netloc, [("Connection", "close")])):
        wire = Wire(machine.base)
        try:
            wire.send(request)
            answer = wire.read_answer()
            expect(answer.status == 200 and answer.closes(), "status %d, close %s" % (answer.status, answer.closes()))
            expect(wire.ended(), "the connection stays open")
        finally:
            wire.close()


def case_a_head_that_cannot_be_served_is_refused_and_closes(machine):
    long_line = "GET /" + "a" * LONGEST_REQUEST_LINE + " HTTP/1.1\r\nHost: " + machine.netloc + "\r\n\r\n"
    for request, status in ((long_line.encode("ascii"), 414), (build("PUT", "/api/health", machine.netloc), 501), (b"garbage\r\n\r\n", 400)):
        wire = Wire(machine.base)
        try:
            wire.send(request)
            answer = wire.read_answer()
            expect(answer.status == status, "status %d, expected %d" % (answer.status, status))
            expect(answer.closes() and wire.ended(), "the connection stays open after %d" % status)
        finally:
            wire.close()


def case_a_source_at_its_share_replaces_its_own_idle_connection(machine):
    wires = [Wire(machine.base) for _ in range(CONNECTIONS_PER_SOURCE)]
    try:
        time.sleep(SETTLE_SECONDS)
        newest = Wire(machine.base)
        wires.append(newest)
        expect(wires[0].ended(), "the idlest connection is not closed")
        expect(machine.call("GET", "/api/health", wire=newest).status == 200, "the new connection is not served")
    finally:
        for wire in wires:
            wire.close()


# -- the disks on the card --------------------------------------------------
#
# Every request here names a system, a disc or a copy the card does not hold, or a drive the machine boots from, so on a Pi
# the cases read the card and change nothing on it.


def case_the_disks_need_a_session(machine):
    for path in ("/api/files", "/api/setup"):
        refused(machine.call("GET", path), 403, "password.required")
    for path in DISK_POSTS:
        refused(machine.call("POST", path, body={}), 403, "password.required")


def case_the_tree_of_files_is_the_viewers(machine):
    answer = machine.call("GET", "/api/files", session=machine.session)
    expect(answer.status == 200, "status %d" % answer.status)
    expect(answer.field("content-type") == "application/json; charset=utf-8", "content type %r" % answer.field("content-type"))
    tree = answer.json()
    expect((tree["name"], tree["kind"], tree["path"], tree["icon"]) == ("Previously", "folder", "/", "home"), "the root is %r" % tree)
    folders = {entry["name"]: entry for entry in tree["entries"]}
    expect(tree["entries"][0]["name"] == "Apps" and "Documents" in folders and "Machines" in folders, "folders %s" % list(folders))
    apps = folders["Apps"]["entries"]
    expect(len(apps) == APPLICATIONS and all(app["kind"] == "application" and app["opens"] and app["version"] for app in apps), "apps %r" % apps)
    for disk in folders.get("Disks", {"entries": []})["entries"]:
        if disk["kind"] == "disk":
            expect(isinstance(disk["booting"], bool) and isinstance(disk["bytes"], int) and disk["path"] == "/Disks/" + disk["id"], "disk %r" % disk)
    for disc in folders.get("Discs", {"entries": []})["entries"]:
        expect(disc["slot"] is None or 0 <= disc["slot"] < SLOTS, "disc %r" % disc)
        expect(isinstance(disc["iso"], bool), "disc %r" % disc)


def case_the_setup_says_what_the_card_holds(machine):
    answer = machine.call("GET", "/api/setup", session=machine.session)
    expect(answer.status == 200, "status %d" % answer.status)
    setup = answer.json()
    expect(len(setup["systems"]) == SYSTEMS and setup["default"] == DEFAULT_SYSTEM and setup["needs"] == SYSTEM_ROOM_BYTES, "setup %r" % setup)
    for system in setup["systems"]:
        expect(isinstance(system["here"], bool) and isinstance(system["booting"], bool) and isinstance(system["size"], int), "system %r" % system)
    expect(setup["room"] is None or isinstance(setup["room"], int), "room %r" % setup["room"])
    expect(setup["emulator"]["here"] is True and setup["emulator"]["newer"] is False, "emulator %r" % setup["emulator"])
    expect(setup["progress"] is None or setup["progress"]["do"] in ("back-up", "restore", "fetch"), "progress %r" % setup["progress"])


def case_a_disk_route_reads_its_own_keys_only(machine):
    for path in DISK_POSTS:
        refused(machine.call("POST", path, session=machine.session, body={"unknown": 1}), 400, "request.unreadable")
        refused(machine.call("POST", path, session=machine.session, body=b'{"slot": 1, "slot": 2}'), 400, "request.unreadable")
    refused(machine.call("POST", "/api/disk/backup", session=machine.session, body={"system": NO_SUCH_SYSTEM, "backup": "x.dd"}), 400, "request.unreadable")


def case_a_disk_there_is_none_of_is_not_booted(machine):
    answer = machine.call("POST", "/api/disk", session=machine.session, body={"disk": NO_SUCH_SYSTEM})
    refused(answer, 409, "disk.no-such")
    expect(answer.json()["asked"] == NO_SUCH_SYSTEM, "asked %r" % answer.json().get("asked"))
    expect(all(field in answer.json() for field in STATUS_FIELDS), "the status does not ride along: %s" % answer.body)
    answer = machine.call("POST", "/api/disk", session=machine.session, body={"disk": "../previously.password"})
    refused(answer, 409, "disk.no-such")
    expect(answer.json()["asked"] is None, "a name outside the rule is handed back")


def case_a_disc_there_is_none_of_stays_out_and_the_boot_disk_stays_in(machine):
    refused(machine.call("POST", "/api/disc", session=machine.session, body={"disc": "no-such-disc.iso"}), 409, "disc.no-such")
    refused(machine.call("POST", "/api/disc/eject", session=machine.session, body={"slot": 0}), 409, "disc.that-is-the-disk")
    for slot in (SLOTS, -1, "1", None):
        refused(machine.call("POST", "/api/disc/eject", session=machine.session, body={"slot": slot}), 409, "disc.no-such-slot")


def case_a_copy_of_a_system_there_is_none_of_is_refused(machine):
    for path, body in (("/api/disk/backup", {"system": NO_SUCH_SYSTEM}), ("/api/disk/restore", {"system": NO_SUCH_SYSTEM, "backup": "x.dd"})):
        answer = machine.call("POST", path, session=machine.session, body=body)
        refused(answer, 409, "setup.no-such-system")
        expect(all(field in answer.json() for field in SETUP_FIELDS), "the setup does not ride along: %s" % answer.body)


# -- deadlines (--slow) -----------------------------------------------------


def expect_closed_at(wire, deadline, what):
    """Fails unless the admin closes WIRE about DEADLINE seconds from now: no sooner than DEADLINE_EARLY_SECONDS before
    it and no later than DEADLINE_SLACK_SECONDS after it, each at most half the deadline or the deadline itself, so a
    short deadline is not taken for another. WHAT names the connection in the failure."""
    started = time.monotonic()
    expect(wire.ended(deadline + min(DEADLINE_SLACK_SECONDS, deadline)), "%s stays open past its deadline of %.1f s" % (what, deadline))
    took = time.monotonic() - started
    expect(took >= deadline - min(DEADLINE_EARLY_SECONDS, deadline / 2), "%s closed after %.1f s, before its deadline of %.1f s" % (what, took, deadline))


def case_an_idle_connection_is_closed_after_its_deadline(machine):
    wire = Wire(machine.base)
    try:
        expect(machine.call("GET", "/api/health", wire=wire).status == 200, "not answered")
        expect_closed_at(wire, machine.idle_seconds, "an idle connection")
    finally:
        wire.close()


def case_a_head_that_never_ends_is_closed_after_its_deadline(machine):
    wire = Wire(machine.base)
    try:
        wire.send(b"GET /api/health HTTP/1.1\r\nHost: " + machine.netloc.encode("ascii") + CRLF)
        expect_closed_at(wire, machine.header_seconds, "a connection with an unfinished head")
    finally:
        wire.close()


# -- the lockout, last because it holds for five minutes -------------------


def case_a_source_that_keeps_guessing_is_stopped(machine):
    expect(machine.sign_in(SECOND_PASSWORD).status == 200, "the right password does not open")
    for _ in range(WRONG_ATTEMPTS):
        refused(machine.sign_in("not the password"), 403, "password.refused")
    refused(machine.sign_in("not the password"), 429, "password.too-many-attempts")
    refused(machine.sign_in(SECOND_PASSWORD), 429, "password.too-many-attempts")


def send_requests(machine, count, interface):
    """Sends COUNT requests one after another and returns the descriptions of the ones that failed.

    INTERFACE tells whether the admin serves its interface, which decides the status of `INTERFACE_PATH`.

    The requests alternate between a connection of their own and one that stays open until the admin ends it or
    KEPT_CONNECTION_REQUESTS have passed.
    """
    routes = REQUEST_ROUTES + ((INTERFACE_PATH, 200 if interface else 404),)
    failures = []
    kept = None
    served = 0
    for index in range(count):
        path, status = routes[index % len(routes)]
        own = index % 2 == 0
        try:
            if not own and (kept is None or served >= KEPT_CONNECTION_REQUESTS):
                if kept is not None:
                    kept.close()
                kept, served = Wire(machine.base), 0
            answer = machine.call("GET", path, wire=None if own else kept)
            served += 0 if own else 1
            if answer.status != status:
                failures.append("request %d, GET %s: status %d, expected %d" % (index, path, answer.status, status))
            if not own and answer.closes():
                kept.close()
                kept = None
        except Exception as error:  # noqa: BLE001 - a request that breaks is a failed request, whatever it broke on
            failures.append("request %d, GET %s: %s: %s" % (index, path, type(error).__name__, error))
            if kept is not None:
                kept.close()
            kept = None
    if kept is not None:
        kept.close()
    return failures


def run_requests(machine, count, interface):
    """Sends COUNT requests, prints how it went, and returns how many failed. INTERFACE is as for `send_requests`."""
    started = time.monotonic()
    failures = send_requests(machine, count, interface)
    seconds = time.monotonic() - started
    for failure in failures[:FAILURES_DESCRIBED]:
        print("FAIL " + failure)
    print("%s %d requests in %.1f s, %d failed" % ("FAIL" if failures else "ok  ", count, seconds, len(failures)))
    return len(failures)


CASES = [value for name, value in globals().items() if name.startswith("case_")]
SLOW_CASES = (case_an_idle_connection_is_closed_after_its_deadline, case_a_head_that_never_ends_is_closed_after_its_deadline)
OPERATING_CASES = (case_stopping_starting_and_restarting_the_next,)


def run(case, machine):
    """Runs one case and returns None, or the text of how it failed."""
    try:
        case(machine)
    except Failure as failure:
        return str(failure)
    except Exception as error:  # noqa: BLE001 - a case that breaks is a failed case, whatever it broke on
        return "%s: %s" % (type(error).__name__, error)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--base", required=True, help="the admin's address, such as http://127.0.0.1:8810")
    parser.add_argument("--claim-code", required=True, help="the claim code the admin shows on its screen, such as admin_server_test hands on")
    parser.add_argument("--slow", action="store_true", help="also run the cases about the idle and header deadlines")
    parser.add_argument("--idle-seconds", type=float, default=IDLE_SECONDS, metavar="S", help="the admin's idle deadline, %(default)s s by default")
    parser.add_argument("--header-seconds", type=float, default=HEADER_SECONDS, metavar="S", help="the admin's head deadline, %(default)s s by default")
    parser.add_argument("--operate", action="store_true", help="also stop, start and restart the emulated NeXT")
    parser.add_argument("--requests", type=int, default=0, metavar="COUNT", help="then send COUNT requests one after another")
    parser.add_argument("--interface", action="store_true", help="the admin serves its interface: `/` must be answered with the page")
    arguments = parser.parse_args()
    machine = Machine(arguments.base, arguments.claim_code, arguments.idle_seconds, arguments.header_seconds)
    failures = 0
    for case in CASES:
        if (case in SLOW_CASES and not arguments.slow) or (case in OPERATING_CASES and not arguments.operate):
            continue
        failure = run(case, machine)
        print("%s %s%s" % ("FAIL" if failure else "ok  ", case.__name__, ": " + failure if failure else ""))
        failures += failure is not None
    if arguments.requests > 0:
        failures += run_requests(machine, arguments.requests, arguments.interface)
    return min(failures, 255)


if __name__ == "__main__":
    sys.exit(main())

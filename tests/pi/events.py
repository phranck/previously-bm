#!/usr/bin/env python3
"""Watches the NeXT's run state on a Raspberry Pi the moment it changes.

The admin streams it at GET /api/test/events (interface/admin-utcp/state_stream.hpp)
as Server-Sent Events: one event of kind state at once, and one more whenever
the state changes. A state names the kernel's commit, test_build, boot and
hdmi_displays, the numbers of the HDMI ports a display is plugged into,
and picture, the HDMI port the picture goes to and its mode's size, with
the port of the cube's second display while it is open,
Previous's running, ready, starts, pending_requests, dialog and screen, what
NeXTSTEP shows (testloop.SCREEN_MEMBER: workspace, power_panel or other),
without the clocks, whether the Control Board shows (MENU_MEMBER), and the
NeXTdimension's i860: whether it is halted, how many traps it has taken for
each kind of fault, and where the last one happened, or null while no board
is active.

    events.py HOST

prints one line per event and flushes it at once, so a watcher of the output
learns of each change as it happens:

    14:02:07 next5 state running=true dialog=none screen=workspace starts=3 commit=abc1234 boot=0011... hdmi_displays=[1] picture=HDMI1:1024x600 menu=false i860_halted=false i860_faults=data_access:2 i860_last=data_access@0xf8001000

The picture is HDMI and its port, a colon and the mode's size, firmware in
place of the port in the firmware's framebuffer, whose port the firmware
chooses, and null while the picture goes nowhere. While the cube's second
display is open, a comma follows with second=HDMI and its port, or
second=none while it is shown on no port, as in picture=HDMI1:1024x768,second=HDMI0.

The i860's faults are the kinds with a count above 0, or none, and its last
fault is none before the first. Without a board the line ends in
dimension=null.

When the stream ends, or cannot be opened, it prints one line that says so
and why, and exits with 1, so a watcher always learns of the end too.

As a library, events(HOST) yields every event as (kind, data), and
wait_for_state(HOST, CONDITION, SECONDS) returns the first state for which
CONDITION is true.

HOST is a name or an address with an optional :PORT, as tests/pi/testloop.py
takes it, and the stream is opened with the admin session testloop.py keeps,
signed in with the password testloop.admin_password() gives. The stream only
reads, so it needs no lease of the Pi.

Only Python's standard library is needed (docs/adr/0008).
"""

import contextlib
import http.client
import json
import socket
import sys
import time

import testloop

# The admin's route that streams the run state (kEventsPath in
# interface/admin-utcp/system_routes.cpp).
EVENTS_ROUTE = "/api/test/events"
# The content type of a stream, which the request asks for.
STREAM_TYPE = "text/event-stream"
# The status of an answer that opens the stream.
HTTP_OK = 200
# The kind of the events that carry the run state (kEventState in
# interface/admin-utcp/state_stream.hpp).
STATE_EVENT = "state"
# The kind of an event that names none, as the HTML standard's parser
# dispatches it.
DEFAULT_EVENT = "message"
# The names of the fields of an event this reader takes; every other field,
# retry and id among them, is left out.
FIELD_EVENT = "event"
FIELD_DATA = "data"
# What separates a field's name from its value, and starts a line that is a
# comment.
FIELD_SEPARATOR = ":"
# The one space after the separator that is not part of the value.
VALUE_SPACE = " "
# What joins the values of several data lines of one event.
DATA_JOINER = "\n"
# The characters a line of the stream ends in: a line feed, or a carriage
# return and a line feed.
LINE_END = "\r\n"
# How long a stream may be silent before the system asks whether the Pi is
# still there, in seconds: `10`. The stream sends nothing while nothing
# changes, so a Pi that went away without closing the connection (switched
# off, or restarted before it could) would otherwise never end it.
KEEPALIVE_IDLE_SECONDS = 10
# How long the system waits between two such questions, in seconds: `5`.
KEEPALIVE_INTERVAL_SECONDS = 5
# How many unanswered questions end the connection: `3`, so a Pi that went
# away ends the stream within KEEPALIVE_IDLE_SECONDS +
# KEEPALIVE_INTERVAL_SECONDS * KEEPALIVE_PROBES, 25 s.
KEEPALIVE_PROBES = 3
# The socket options that set the three, by their names in Python's socket
# module: the idle time is TCP_KEEPIDLE on Linux and TCP_KEEPALIVE on macOS.
KEEPALIVE_OPTIONS = ((("TCP_KEEPIDLE", "TCP_KEEPALIVE"), KEEPALIVE_IDLE_SECONDS),
                     (("TCP_KEEPINTVL",), KEEPALIVE_INTERVAL_SECONDS),
                     (("TCP_KEEPCNT",), KEEPALIVE_PROBES))
# How a line printed for an event starts: the local time.
TIME_FORMAT = "%H:%M:%S"
# The members of a state a printed line names, each as (object, member, name
# on the line).
LINE_MEMBERS = (("previous", "running", "running"), ("previous", "dialog", "dialog"),
                ("previous", "screen", "screen"), ("previous", "starts", "starts"),
                ("kernel", "commit", "commit"), ("kernel", "boot", "boot"),
                ("kernel", "hdmi_displays", "hdmi_displays"))
# The member of the kernel's object that names where the picture goes,
# {"port":P,"width":W,"height":H} or null (WritePicture() in
# interface/admin-utcp/system_state.cpp), its members, and its name on a line,
# which names it after LINE_MEMBERS. SECOND_MEMBER, the port of the cube's
# second display or null, is there only while the emulator has it open.
PICTURE_MEMBER = "picture"
PORT_MEMBER = "port"
WIDTH_MEMBER = "width"
HEIGHT_MEMBER = "height"
SECOND_MEMBER = "second"
# How a line writes a picture on an HDMI port, and one in the firmware's
# framebuffer, whose port is null.
PICTURE_FORMAT = "HDMI%d:%dx%d"
FIRMWARE_PICTURE_FORMAT = "firmware:%dx%d"
# How a line adds the cube's second display on an HDMI port, and one shown on
# no port.
SECOND_FORMAT = ",second=HDMI%d"
SECOND_NOWHERE = ",second=none"
# The member of a state that says whether the Control Board shows, true or false, at
# the state's top level (WriteRunStateWithoutClocks() in
# interface/admin-utcp/system_state.hpp), and its name on a line, which names
# it after LINE_MEMBERS. tests/pi/checks.py waits for it to open and close.
MENU_MEMBER = "menu"
# How a line writes a value that is no string, as JSON without spaces, so a
# list such as the HDMI ports stays one word: `,` between items and `:` after a key.
JSON_SEPARATORS = (",", ":")
# The member of a state that names the NeXTdimension's i860, null while no
# board is active, and its members (WriteRunStateWithoutClocks() in
# interface/admin-utcp/system_state.hpp). The first two are testloop.py's,
# whose run reads them as well.
DIMENSION_MEMBER = testloop.DIMENSION_MEMBER
HALTED_MEMBER = testloop.HALTED_MEMBER
FAULTS_MEMBER = "faults"
LAST_FAULT_MEMBER = "last_fault"
KIND_MEMBER = "kind"
ADDRESS_MEMBER = "address"
# What a line names the i860 with while no board is active, or in a state of
# a kernel that does not name it.
NO_BOARD_WORD = "dimension=null"
# The names on a line for the i860's halt, the faults it has taken and its
# last fault.
HALTED_NAME = "i860_halted"
FAULTS_NAME = "i860_faults"
LAST_FAULT_NAME = "i860_last"
# What a line says for no fault taken, and for no last fault.
NO_FAULT = "none"
# How a line writes one kind's count, joins the counts of several kinds, and
# writes the last fault's kind and address.
COUNT_FORMAT = "%s:%d"
COUNT_JOINER = ","
LAST_FAULT_FORMAT = "%s@0x%08x"
# Why the command's stream ended where its connection ended without an error.
ENDED_BY_THE_PI = "the stream's connection ended"


class EventsTimedOut(testloop.TestLoopError):
    """The deadline events() was given passed before the next event came."""


def parse_events(lines):
    """Yields each event in LINES, the lines of a stream as bytes, each with
    or without its line end, as (kind, data), DATA a string.

    It reads the stream as the HTML standard's parser does: a blank line ends
    an event, a line that starts with FIELD_SEPARATOR is a comment, a field's
    name ends at the first FIELD_SEPARATOR and one VALUE_SPACE after it is
    not part of its value, FIELD_EVENT names the kind and every FIELD_DATA
    adds a line to the data. An event without data is not yielded, a kind
    that is empty or missing is DEFAULT_EVENT, and every other field, retry
    and id among them, is left out, as is an event the lines end before its
    blank line."""
    kind, data = "", []
    for raw in lines:
        line = raw.decode("utf-8", "replace").rstrip(LINE_END)
        if not line:
            if data:
                yield kind or DEFAULT_EVENT, DATA_JOINER.join(data)
            kind, data = "", []
            continue
        if line.startswith(FIELD_SEPARATOR):
            continue
        name, _, value = line.partition(FIELD_SEPARATOR)
        if value.startswith(VALUE_SPACE):
            value = value[len(VALUE_SPACE):]
        if name == FIELD_EVENT:
            kind = value
        elif name == FIELD_DATA:
            data.append(value)


def keep_alive(sock):
    """Has the system ask SOCK's peer whether it is still there after
    KEEPALIVE_IDLE_SECONDS of silence, every KEEPALIVE_INTERVAL_SECONDS, and
    end the connection after KEEPALIVE_PROBES questions without an answer.
    An option the system does not have is left at its default."""
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
    for names, value in KEEPALIVE_OPTIONS:
        option = next((getattr(socket, name) for name in names if hasattr(socket, name)), None)
        if option is not None:
            sock.setsockopt(socket.IPPROTO_TCP, option, value)


def request_stream(host, cookie):
    """Asks HOST, at the address of it that answers (testloop.answering()),
    for its event stream with the session COOKIE, a Cookie header, and
    returns the connection's socket and the answer, whose head is read.
    Raises testloop.NoAnswer where HOST cannot be reached, and forgets the
    address then, as testloop.exchange() does."""
    connection = None
    try:
        connection = http.client.HTTPConnection(testloop.answering(host), timeout=testloop.HTTP_TIMEOUT_SECONDS)
        connection.connect()
        sock = connection.sock
        keep_alive(sock)
        connection.request("GET", EVENTS_ROUTE, headers={"Cookie": cookie, "Accept": STREAM_TYPE})
        return sock, connection.getresponse()
    except (OSError, http.client.HTTPException) as error:
        if connection is not None:
            connection.close()
        testloop.ANSWERING.pop(host, None)
        raise testloop.NoAnswer("GET %s: %s" % (EVENTS_ROUTE, error)) from None


def open_stream(host):
    """Opens HOST's event stream with the admin session testloop.session()
    keeps, and returns the stream's socket and its answer, whose head is
    read. The answer holds the connection from then on (http.client hands it
    over for an answer that ends with its connection), and closing the
    answer closes it.

    A Pi that restarted has forgotten the session, which its answer says
    (testloop.REASON_PASSWORD_REQUIRED); the stream is asked for once more
    with a new session then, as testloop.request() does. Raises
    testloop.Refused where the admin refuses the stream, and
    testloop.NoAnswer where HOST cannot be reached."""
    for signed_in_before in (True, False):
        sock, response = request_stream(host, testloop.session(host))
        if response.status == HTTP_OK:
            return sock, response
        with response:
            body = response.read().decode("utf-8", "replace").strip()
        sock.close()
        refused = testloop.Refused("GET", EVENTS_ROUTE, response.status, body)
        if refused.reason != testloop.REASON_PASSWORD_REQUIRED or not signed_in_before:
            raise refused
        testloop.SESSIONS.pop(host, None)


def read_lines(sock, response, deadline):
    """Yields the lines of RESPONSE, the answer read from SOCK, as they come.

    Returns once the connection ends: the Pi closed it, reset it, or did not
    answer the questions keep_alive() has the system ask, which fails a read
    with ETIMEDOUT. Raises EventsTimedOut once DEADLINE, a time.monotonic()
    time, passes before the next line is in, which the socket's own timeout
    tells, a TimeoutError without an errno; None waits for as long as the
    connection lasts."""
    while True:
        if deadline is None:
            sock.settimeout(None)
        else:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise EventsTimedOut("no event came before the deadline")
            sock.settimeout(remaining)
        try:
            line = response.readline()
        except TimeoutError as error:
            if error.errno is None:
                raise EventsTimedOut("no event came before the deadline") from None
            return
        except (OSError, http.client.HTTPException):
            return
        if not line:
            return
        yield line


def events(host, deadline=None):
    """Yields each event of HOST's stream as (kind, data), DATA the event's
    JSON read into Python's values, and returns once the stream's connection
    ends.

    The first event is the state at the moment the stream opens. Raises what
    open_stream() raises, EventsTimedOut once DEADLINE, a time.monotonic()
    time, passes before the next event (None waits for as long as the
    connection lasts), and testloop.TestLoopError for data that is no JSON.
    The connection is closed when the caller stops reading."""
    sock, response = open_stream(host)
    with response:
        for kind, data in parse_events(read_lines(sock, response, deadline)):
            try:
                decoded = json.loads(data)
            except ValueError:
                raise testloop.TestLoopError("%s sent a %s event whose data is no JSON: %r" % (host, kind, data)) from None
            yield kind, decoded


def wait_for_state(host, condition, seconds, source=events):
    """The first state HOST's stream sends for which CONDITION(state) is
    true, the state as a dict.

    The stream sends the state as it is when it opens, so a state that holds
    already is returned at once. Raises testloop.TestLoopError when none
    comes within SECONDS or the stream ends before one does, and what
    events() raises. SOURCE yields the events for a host and a deadline, as
    events() does, which is the default; a test gives another."""
    deadline = time.monotonic() + seconds
    try:
        with contextlib.closing(source(host, deadline)) as stream:
            for kind, data in stream:
                if kind == STATE_EVENT and condition(data):
                    return data
    except EventsTimedOut:
        raise testloop.TestLoopError("%s reached no such state within %s s" % (host, seconds)) from None
    raise testloop.TestLoopError("the event stream of %s ended before it reached such a state" % host)


def word(value):
    """VALUE as a line names it: a string as it is, anything else as JSON
    writes it with JSON_SEPARATORS, such as true, null or [0,1]."""
    return value if isinstance(value, str) else json.dumps(value, separators=JSON_SEPARATORS)


def picture_word(picture):
    """How a line names PICTURE, the kernel's PICTURE_MEMBER: PICTURE_FORMAT
    with its port and size, FIRMWARE_PICTURE_FORMAT with its size where its
    port is null, and null where it is null or missing. Where it has
    SECOND_MEMBER, SECOND_FORMAT with its port follows, or SECOND_NOWHERE
    where it is null."""
    if not isinstance(picture, dict):
        return word(None)
    size = (picture.get(WIDTH_MEMBER), picture.get(HEIGHT_MEMBER))
    port = picture.get(PORT_MEMBER)
    text = FIRMWARE_PICTURE_FORMAT % size if port is None else PICTURE_FORMAT % ((port,) + size)
    if SECOND_MEMBER in picture:
        second = picture[SECOND_MEMBER]
        text += SECOND_NOWHERE if second is None else SECOND_FORMAT % second
    return text


def dimension_words(board):
    """The words a line names the i860 with, BOARD a state's DIMENSION_MEMBER:
    NO_BOARD_WORD where it is null or missing, and otherwise whether the i860
    is halted, each kind of fault it has taken with its count, in the order
    the state names them (NO_FAULT for none), and its last fault's kind and
    address (NO_FAULT before the first)."""
    if not isinstance(board, dict):
        return [NO_BOARD_WORD]
    counts = board.get(FAULTS_MEMBER) or {}
    taken = COUNT_JOINER.join(COUNT_FORMAT % (fault, count) for fault, count in counts.items() if count)
    last = board.get(LAST_FAULT_MEMBER)
    last_word = LAST_FAULT_FORMAT % (last[KIND_MEMBER], last[ADDRESS_MEMBER]) if isinstance(last, dict) else NO_FAULT
    return ["%s=%s" % (HALTED_NAME, word(board.get(HALTED_MEMBER))), "%s=%s" % (FAULTS_NAME, taken or NO_FAULT),
            "%s=%s" % (LAST_FAULT_NAME, last_word)]


def describe(kind, data):
    """What the line for an event of KIND with DATA says after the time and
    the host: a state's LINE_MEMBERS, its picture as picture_word() names it,
    and its MENU_MEMBER as name=value, null where one is missing, and its i860 as dimension_words() names it, and any
    other event's data as JSON."""
    if kind != STATE_EVENT or not isinstance(data, dict):
        return "%s %s" % (kind, json.dumps(data, separators=JSON_SEPARATORS))
    members = ["%s=%s" % (name, word((data.get(part) or {}).get(member))) for part, member, name in LINE_MEMBERS]
    members.append("%s=%s" % (PICTURE_MEMBER, picture_word((data.get("kernel") or {}).get(PICTURE_MEMBER))))
    members.append("%s=%s" % (MENU_MEMBER, word(data.get(MENU_MEMBER))))
    return "%s %s" % (kind, " ".join(members + dimension_words(data.get(DIMENSION_MEMBER))))


def say(host, words):
    """Prints one line about HOST: the time, HOST and WORDS, flushed at once."""
    print("%s %s %s" % (time.strftime(TIME_FORMAT), host, words), flush=True)


def main(arguments):
    """Prints a line for every event of the stream of the host ARGUMENTS
    name, and one when the stream ends, and returns testloop.EXIT_FAILED
    then; testloop.EXIT_USAGE, with the usage printed, for any other
    arguments."""
    if len(arguments) != 1:
        print(__doc__.strip())
        return testloop.EXIT_USAGE
    host = arguments[0]
    try:
        for kind, data in events(host):
            say(host, describe(kind, data))
        reason = ENDED_BY_THE_PI
    except testloop.TestLoopError as error:
        reason = str(error)
    say(host, "ended: %s" % reason)
    return testloop.EXIT_FAILED


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

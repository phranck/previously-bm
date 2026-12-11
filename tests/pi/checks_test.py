#!/usr/bin/env python3
"""Tests of checks.py's logic that needs no Pi: reading the stream, working
out the speed from two readings of the structured state, waiting for the Cockpit
on the stream of state events, the tone check's keys, its count of each tone's lines in
the log, its reading of the output in use from the log and of the tone's
length from its header, and its decision whether a tone held, the
admin-password check's keys, the passwords it draws, its steps through the
Cockpit and over HTTP and the Pi's own password set back after each of them
that fails, the menu-keys check's reading of the settings file and previous.cfg, its turns of a value and back,
and both files put back after a step that fails, the arm-boost check's reading and turning of config.txt's boost
line, its reading of the ARM's clock from the log, and its config.txt put back
after a step that fails, the software-download check's reading of the catalog,
the lookup's answer, the download's state and the tree, and its catalog and
previous.cfg put back after a step that fails, the system-fetch check's choice
of a system, its reading of the job's record and its deadline, the fetched
disk's SHA-1 read back a part an ask and compared with the local disk, and its
previous.cfg and card put back after a step that fails, the admin-client
check's start of the Pi before its password is removed, its call of
client_test.py, and the shared password given back after the lockout and
after a step that fails, waiting on the
stream of state events for the NeXT and
for what NeXTSTEP shows, waiting for NeXTSTEP to be quiet, shutting NeXTSTEP
down from its Power panel, switching the NeXT on, keeping the lease through a
wait as long as the lease, the network check with the lines of the name and
the clock it waits for in the log, keeping the Pi's log and bringing the NeXT
back to its Workspace after a start that failed, the scheduler check's quote
of the log's line, putting a kernel on the Pi with --kernel, the series of
starts with --starts, finding the title bar, the pointer and the drag,
spacing the load check's mouse requests at its pace, counting the pixels in which two pictures differ with ImageMagick, and reading the
window a connection's peer offers, from a listener on this Mac where its
sockets give TCP_CONNECTION_INFO, and the card-hold check's reading of
ping's replies, its gaps, round trips and lost pings over the holds, and its
retries of a hold that was not taken, and the restart-sign-in check's three
restarts, through each of which the browser's session has to stay signed in.

    python3 tests/pi/checks_test.py

The Pi is played by stand-ins for testloop's requests and for the stream of
state events, as the admin answers them. The tests of the pictures need
ImageMagick's magick on the PATH and are skipped where it is not. Only Python's standard library is needed besides
(docs/adr/0008).
"""

import array
import contextlib
import datetime
import hashlib
import http
import io
import itertools
import json
import math
import os
import re
import shutil
import socket
import tempfile
import threading
import time
import unittest
import unittest.mock
import urllib.parse

import checks
import events
import pilock
import profiler
import profiler_recording
import screens
import terminal_client
import testloop
from screens import recording

# A screenshot of next4's Workspace with a File Viewer whose title bar runs from 178, 213 for 604
# pixels and whose frame is 468 rows high, with the NeXTdimension's picture. Recorded on November 12, 2026.
FILE_VIEWER = "next4-2026-11-12-file-viewer.ppm.gz"
# The File Viewer's title bar and height in that recording, as measured on it.
FILE_VIEWER_BAR = (178, 213, 604)
FILE_VIEWER_HEIGHT = 468
# The Workspace on next4 with a File Viewer, recorded on November 4, 2026.
WORKSPACE_RECORDING = "next4-2026-11-04-workspace.ppm.gz"
# The File Viewer's title bar in that recording, as measured on it.
WORKSPACE_FIRST_BAR = (355, 62, 604)
# NeXTSTEP's Workspace menu's width and the rows of its black title, in pixels: `92` and `20`.
MENU_WIDTH = 92
MENU_TITLE_ROWS = 20

# The size of the pictures these tests make: `1120` by `832`, a screenshot's.
WIDTH = 1120
HEIGHT = 832
# The gray of the background of the pictures these tests make, NeXTSTEP's desktop's.
BACKGROUND = bytes((0x55, 0x55, 0x77))
# A white pixel.
WHITE = b"\xff\xff\xff"

# The readings SharesTest works out the speed between, the figures TestShares in
# emulator/previous/machine/machine_test.cpp gives SharesBetween(): both clocks at `33` MHz, ten seconds apart, the
# m68k's count 66 million cycles on, 20% of its clock, and the i860's 165 million on, half of its clock.
MEGAHERTZ = 33
BEFORE_MICROSECONDS = 1000000
AFTER_MICROSECONDS = 11000000
BEFORE_M68K = 4000000
AFTER_M68K = 70000000
BEFORE_I860 = 1000000
AFTER_I860 = 166000000
# The i860's count in a later reading whose board the earlier had not: a tenth of its clock in ten seconds.
NEW_BOARD_I860 = 33000000
# The m68k's count in a later reading after the NeXT started again, below the earlier reading's.
RESTARTED_M68K = 3300000
# How often the NeXT had started in the readings, and once more.
STARTS = 1
STARTS_AGAIN = 2

# The shortened waits of the tests that wait for the state, in seconds: a deadline, the pause between two asks, and
# how much later than its deadline a wait may end at most.
QUICK_SECONDS = 0.2
QUICK_POLL_SECONDS = 0.01
LATE_SECONDS = 1.0
# The Pi the tests act on, by the name pilock.py leases it under, the session they act for, and the model its status
# names, whose firmware loads previously-pi4.img (testloop.BOARDS).
PI = "next4"
SESSION = "checks-test-session"
PI_MODEL = "Raspberry Pi 4"
# Models the status names: one with a fan connector, and two without one whose names start as one with it does
# (testloop.FAN_CONNECTOR_MODELS).
FAN_MODEL = "Raspberry Pi 5"
NO_FAN_MODEL = "Raspberry Pi 500"
NO_FAN_LITE_MODEL = "Raspberry Pi CM5 Lite"
# What a stand-in for the menu check's Cooling panel says, as the end of the check's line.
COOLING_CLAUSE = "no Cooling... on a %s" % PI_MODEL
# The header that defines the settings, and the fan's macros there with the value checks.py gives each.
SETTINGS_HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "core", "settings", "settings.h")
FAN_DEFINITIONS = (("PRVSLY_SETTING_FAN", '"%s"' % checks.FAN_SETTING),
                   ("PRVSLY_FAN_HOLD", '"%s"' % checks.FAN_HOLD),
                   ("PRVSLY_FAN_ON_OFF", '"%s"' % checks.FAN_ON_OFF),
                   ("PRVSLY_FAN_INTERVAL", '"%s"' % checks.FAN_INTERVAL),
                   ("PRVSLY_FAN_CONTINUOUS", '"%s"' % checks.FAN_CONTINUOUS),
                   ("PRVSLY_SETTING_FAN_TARGET", '"%s"' % checks.FAN_TARGET_SETTING),
                   ("PRVSLY_SETTING_FAN_ON_TEMP", '"%s"' % checks.FAN_ON_TEMP_SETTING),
                   ("PRVSLY_FAN_TEMP_MIN", str(checks.FAN_TEMP_MIN)),
                   ("PRVSLY_FAN_TEMP_MAX", str(checks.FAN_TEMP_MAX)),
                   ("PRVSLY_FAN_TEMP_STEP", str(checks.FAN_TEMP_STEP)),
                   ("PRVSLY_SETTING_FAN_TARGET_DEFAULT", str(checks.FAN_TARGET_DEFAULT)),
                   ("PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT", str(checks.FAN_ON_TEMP_DEFAULT)))
# The kernel's file the Pi 4 loads, and one it does not, as a scratch series named one.
LOADED_KERNEL = "previously-pi4.img"
UNLOADED_KERNEL = "div2.img"
# The banner of a committed build, and the commit it names (kernel_build.BANNER).
KERNEL_COMMIT = "abc1234"
KERNEL_BANNER = "Previously 0.2.0 (%s, Previous r1858)" % KERNEL_COMMIT
# The banner of a build of uncommitted changes from the same commit (version.DIRTY_SUFFIX).
DIRTY_KERNEL_BANNER = "Previously 0.2.0 (%s-dirty, Previous r1858)" % KERNEL_COMMIT
# The seconds a stand-in power_off() reports until the Power panel and from Return until the NeXT is off.
PANEL_SECONDS = 12
OFF_SECONDS = 7
# The seconds a stand-in switch_on() reports until the Workspace.
SWITCH_ON_SECONDS = 42
# What a state names as NeXTSTEP's screen where it shows neither the Workspace nor the Power panel, as the kernel names
# it (testloop.SCREEN_MEMBER).
OTHER_SCREEN = "other"
# How a stand-in stream of state events goes on after its states (StandInStream): its connection ends, or it sends
# nothing more until the wait's deadline passes, which the stand-in tells at once.
STREAM_ENDS = "ends"
STREAM_HOLDS = "holds"
# Why a stand-in stream of state events cannot be opened, as testloop.NoAnswer says it for a Pi that resets the
# connection.
STREAM_UNANSWERED = "GET %s: [Errno 54] Connection reset by peer" % events.EVENTS_ROUTE
# How the admin of a kernel without the stream refuses it: `404` and the reason kReasonNotFound in
# interface/admin-frame/reasons.hpp.
STREAM_REFUSED_STATUS = 404
STREAM_REFUSED_BODY = '{"ok":false,"reason":"request.not-found"}'
# How the admin refuses a stream while it has none left: `503` and the reason kReasonTooManyStreams in
# interface/admin-frame/reasons.hpp, which checks.REASON_TOO_MANY_STREAMS names.
STREAM_FULL_STATUS = 503
STREAM_FULL_BODY = '{"ok":false,"reason":"%s"}' % checks.REASON_TOO_MANY_STREAMS
# A bound for the kernel's upload below any time it can take, so even the stand-in's instant upload is too slow: `-1`.
EVERY_UPLOAD_IS_SLOW = -1
# The size in bytes of a test kernel whose upload takes longer than UPLOAD_SECONDS_MIN on next5: `9908520`.
LARGE_KERNEL_BYTES = 9908520
# The seconds an upload of LARGE_KERNEL_BYTES took on next5, more than UPLOAD_SECONDS_MIN and within its limit: `17`.
LARGE_KERNEL_UPLOAD_SECONDS = 17
# A tone's length below any time a picture can take, so even the stand-in's instant picture comes too late: `-1`.
EVERY_PICTURE_IS_LATE = -1

# The Cockpit's picture at its smallest, the mockup's, as a screenshot gives it while the menu shows: `800` by `600`
# pixels (kPictureWidth and kPictureHeight in interface/f12/menu_layout.hpp).
MENU_PICTURE_WIDTH = 800
MENU_PICTURE_HEIGHT = 600
# Lines of the Pi's log as the kernel writes them: a tone played the NeXT's way and one played straight to the output
# (prvsly_next_sound_test_tone() in emulator/previous/sound/sound_calls.cpp), the sound starting on HDMI1 and on a USB
# sound device whose product name holds spaces, and that device removed (boards/raspberry-pi/sound/sound_output.cpp).
NEXT_TONE_LINE = "Nov 18 14:23:35.10 prvsly: sound: test tone, 440 Hz at 44100 Hz (the NeXT's way)"
TEST_TONE_LINE = "Nov 18 14:23:37.15 prvsly: sound: test tone, 440 Hz at 48000 Hz"
HDMI_OUTPUT_LINE = "Nov 18 14:20:01.00 sound: HDMI1 sound, 48000 Hz"
USB_OUTPUT_LINE = "Nov 18 14:21:00.00 sound: USB Audio Device sound, 48000 Hz"
USB_REMOVED_LINE = "Nov 18 14:22:00.00 sound: USB Audio Device removed"
# The names of the outputs in those lines.
HDMI_OUTPUT = "HDMI1"
USB_OUTPUT = "USB Audio Device"
# Each tone's line, by whether it is played the NeXT's way (checks.Tone.next_way).
TONE_LINES = {True: NEXT_TONE_LINE, False: TEST_TONE_LINE}
# How the header defines the tone's length, and the length a header of the tests defines: `7`, a length the tree's
# header does not give.
TONE_LENGTH_DEFINITION = "inline constexpr unsigned kToneSeconds = %d;\n"
HEADER_TONE_SECONDS = 7
# The kiosk's age after which a NeXT counts as started, and NeXTSTEP's wait to switch itself off, as their headers
# define them (interface/admin-emulator/kiosk.hpp, core/next/next_shutdown.hpp), and the numbers the tests write.
KIOSK_DEFINITION = "inline constexpr std::uint32_t kBootedAfterSeconds = %d;\n"
SHUTDOWN_DEFINITION = "  static constexpr double kWaitSeconds = %.1f;\n"
HEADER_BOOTED_AFTER_SECONDS = 90
HEADER_SHUTDOWN_SECONDS = 45.5
# What ToneHeldTest gives require_tone_held(): a tone's length, a picture's seconds after Space within it and how far a
# late one lies past it, the pixels the pointer changed, and a folder for the pictures, which the failures name. The
# pixels and their box are those the check by hand on next5 found on 2026-11-18 (#163).
TONE_SECONDS = 2
PICTURE_SECONDS = 0.77
LATE_PICTURE_SECONDS = 0.01
POINTER_PIXELS = 192
POINTER_BOX = (399, 299, 529, 314)
PICTURES_FOLDER = "/pictures/checks-tone-test"
# What ToneCheckTest's stand-ins note among the requests: a settled screenshot, a screenshot, and a read of the log.
SETTLED_SCREENSHOT = "settled screenshot"
SCREENSHOT = "screenshot"
LOG_READ = "log since the start"

# The passwords of AdminPasswordCheckTest: the Pi's own, which takes characters no key types alone, as a password the
# check never types, the two that differ, and the one the check sets.
ORIGINAL_PASSWORD = "The Pi's own password!"
FIRST_PASSWORD = "first12345678"
SECOND_PASSWORD = "second12345678"
TEMPORARY_PASSWORD = "temporary12345678"
# What an error of the admin-password check itself names in AdminPasswordCheckTest.
CHECK_FAULT = "a fault of the check"
# The passwords TemporaryPasswordTest draws, as the check draws them, and the characters its stand-in for
# secrets.choice() makes each draw of, which repeat the Pi's own password and then one drawn before, so that only two
# differ.
DRAWN_PASSWORDS = 3
REPEATED_DRAWS = ("a", "a", "b", "b", "c")
DIFFERENT_DRAWS = 2

# The address WindowTest's listener takes a port on: this Mac's own, `127.0.0.1`.
LOOPBACK = "127.0.0.1"
# Where among the fields checks.CONNECTION_INFO_START reads `tcpi_maxseg` is, the connection's segment size in bytes,
# which the system also gives as TCP_MAXSEG: `7`.
MAXSEG_FIELD = 7
# The window the stand-in admin of WindowTest offers, in bytes: `64240`, as the Pi's stack offers it.
PI_WINDOW = 64240


def clock(cycles):
    """A clock of a speed reading with CYCLES at MEGAHERTZ, as the admin writes it, or None for None."""
    return None if cycles is None else {checks.CYCLES_MEMBER: cycles, checks.MEGAHERTZ_MEMBER: MEGAHERTZ}


def speed_state(microseconds, m68k, i860=None, starts=STARTS):
    """A structured state with a speed reading at MICROSECONDS, the m68k's count M68K and the i860's I860 (None for no
    board), and STARTS starts of the NeXT, as the admin writes it."""
    return {testloop.PREVIOUS_MEMBER: {testloop.RUNNING_MEMBER: True, testloop.STARTS_MEMBER: starts,
                                       testloop.DIALOG_MEMBER: testloop.NO_DIALOG},
            checks.SPEED_MEMBER: {checks.UPTIME_MEMBER: microseconds, checks.M68K_MEMBER: clock(m68k),
                                  checks.I860_MEMBER: clock(i860)},
            checks.MENU_MEMBER: False}


def next_state(running=True, dialog=testloop.NO_DIALOG, menu=False, screen=OTHER_SCREEN):
    """A structured state in which the NeXT runs where RUNNING, waits in DIALOG, shows the Cockpit where MENU, and
    NeXTSTEP shows SCREEN, OTHER_SCREEN by default, or a state of a kernel that does not say what NeXTSTEP shows for
    None. Its Previous's members are those of a state event as well."""
    previous = {testloop.RUNNING_MEMBER: running, testloop.STARTS_MEMBER: STARTS, testloop.DIALOG_MEMBER: dialog}
    if screen is not None:
        previous[testloop.SCREEN_MEMBER] = screen
    return {testloop.PREVIOUS_MEMBER: previous, checks.SPEED_MEMBER: None, checks.MENU_MEMBER: menu}


# The state of a NeXT that is switched off.
SWITCHED_OFF = next_state(running=False, dialog=testloop.SWITCHED_OFF_DIALOG)
# The states of a running NeXT whose NeXTSTEP shows the Workspace, and its Power panel.
WORKSPACE = next_state(screen=testloop.WORKSPACE_SCREEN)
POWER_PANEL = next_state(screen=testloop.POWER_PANEL_SCREEN)
# The calls from another core a stand-in kernel counts in SchedulerTest: `3`.
SCHEDULER_CALLS = 3
# The lines of a log as the kernel writes them (log source after the time): the first two calls from other cores that
# Circle's scheduler logs, the line of the name's answer (responder.cpp) and the line of the clock (clock.cpp).
FIRST_YIELD_LINE = "Nov 11 08:01:00.00 sched: Yield on core 1 (return address 0x1234), tasks run on core 0 only"
SECOND_YIELD_LINE = "Nov 11 08:01:05.00 sched: usSleep on core 2 (return address 0x5678), tasks run on core 0 only"
NAME_LINE = "Nov 11 08:00:10.00 network: Answers to next4.local"
CLOCK_LINE = "Nov 11 08:00:12.00 network: Time set from NTP: 1793721706 s since 1970, UTC"
# A line of the log that says neither, and why a log could not be read in the tests.
OTHER_LINE = "Nov 11 08:00:01.00 prvsly: the NeXT starts"
LOG_UNREADABLE = "the Pi did not answer"
# The lines of a log as the kernel writes them where a request on the hub's control endpoint failed: the xHCI
# endpoint's transfer error (xhciendpoint.cpp) and the hub device's line for the request it could not make on a port
# (usbstandardhub.cpp).
TRANSFER_ERROR_LINE = "Nov 11 08:00:03.00 xhciep: Transfer error 4 on endpoint 1"
HUB_PORT_LINE = "Nov 11 08:00:03.00 usbdev1: Cannot clear C_PORT_CONNECTION (port 2)"


def log_text(*lines):
    """LINES as the text of a log file: each line ends with a line end."""
    return "".join(line + "\n" for line in lines)


# A log in which Circle's scheduler took two yields from another core.
YIELD_LOG = log_text(OTHER_LINE, FIRST_YIELD_LINE, SECOND_YIELD_LINE)


def scheduler_state(calls):
    """A structured state whose kernel counts CALLS calls from another core, as the admin writes it, or
    whose kernel does not count them for None."""
    kernel = {} if calls is None else {checks.SCHEDULER_CALLS_MEMBER: calls}
    return dict(next_state(), **{checks.KERNEL_MEMBER: kernel})


# A config.txt with its boost line in [pi4], as card/config.txt holds it, and the line's form for each value.
BOOSTED_CONFIG = "[all]\narm_64bit=1\n\n[pi4]\narm_boost=1\n\n[pi5]\n"
UNBOOSTED_CONFIG = "[all]\narm_64bit=1\n\n[pi4]\narm_boost=0\n\n[pi5]\n"
# Lines of the kernel's start as boards/raspberry-pi/kernel/pi_kernel.cpp writes them: the ARM at 1500 MHz, and at
# 1800 MHz with arm_boost=1.
SLOW_CLOCK_LINE = "Nov 21 09:00:01.00 kernel: CPU clock 1500 MHz (600 to 1500 MHz)"
FAST_CLOCK_LINE = "Nov 21 09:00:01.00 kernel: CPU clock 1800 MHz (600 to 1800 MHz)"
# Those clocks as checks.cpu_clock() reads them.
SLOW_CLOCK = checks.Clock(1500, 600, 1500)
FAST_CLOCK = checks.Clock(1800, 600, 1800)
# What a stand-in menu_closed() says in ArmBoostCheckTest.
MENU_CLOSED = "the Cockpit was closed"
# The steps ArmBoostCheckTest's stand-ins note in order: the wait for the Workspace, and a turn of the switch.
WORKSPACE_STEP = "workspace"
TURN_STEP = "turn"


class StandInAdmin:
    """testloop.request() as the admin answers it: each ask of the structured state gets the next of STATES, the last
    one over and over, and the request to switch the NeXT on gets ACTION. SENT lists the paths asked, in order, and
    REQUESTS each request's path, body and method, in the same order."""

    def __init__(self, states, action=None):
        self.states = list(states)
        self.action = action if action is not None else {testloop.ACCEPTED_MEMBER: True}
        self.sent = []
        self.requests = []

    def __call__(self, host, path, data=None, method="GET", timeout=None, repeatable=None):
        """Answers one request for PATH on HOST."""
        self.sent.append(path)
        self.requests.append((path, data, method))
        if path == testloop.SYSTEM_STATE_ROUTE:
            answer = self.states.pop(0) if len(self.states) > 1 else self.states[0]
        elif path == checks.RESTART_NEXT_ROUTE:
            answer = self.action
        else:
            raise AssertionError("an unexpected request for %s" % path)
        return json.dumps(answer).encode("utf-8")

    def stream(self, host, deadline):
        """events.events() as the admin's stream of state events answers it, from the same STATES: each event is the
        next of STATES, and once only the last is left, the stream sends it once and then tells that DEADLINE, a
        time.monotonic() time, passed (events.EventsTimedOut), as the admin's stream sends nothing while nothing
        changes. The opening adds events.EVENTS_ROUTE to SENT, so that it shows in order among the requests. A state
        the wait stops at is taken, so the next opening starts with the state after it."""
        self.sent.append(events.EVENTS_ROUTE)
        while len(self.states) > 1:
            yield events.STATE_EVENT, self.states.pop(0)
        yield events.STATE_EVENT, self.states[0]
        raise events.EventsTimedOut("no event came before the deadline")

    def count(self, path):
        """How often PATH was asked."""
        return self.sent.count(path)

    def key(self, host, usage):
        """testloop.key() as the admin takes it: SENT gets the key's USAGE, so the keys show in order among the
        paths."""
        self.sent.append(usage)


class StandInStream:
    """events.events() as the admin's stream of state events answers it. Each opening takes the next of OPENINGS, the
    last one over and over: an exception, which the opening raises, or a pair of the states the stream sends and how
    it goes on after them, STREAM_ENDS or STREAM_HOLDS. A stream that holds tells at once that its deadline passed,
    or, where UNTIL_DEADLINE, sends nothing more until it has, as the admin's stream does while nothing changes. Each
    opening adds events.EVENTS_ROUTE to the SENT of ADMIN, a StandInAdmin, where one is given, so that it shows in
    order among the requests. OPENED counts the openings."""

    def __init__(self, openings, admin=None, until_deadline=False):
        self.openings = list(openings)
        self.admin = admin
        self.until_deadline = until_deadline
        self.opened = 0

    def __call__(self, host, deadline):
        """Opens the stream of HOST until DEADLINE, a time.monotonic() time."""
        self.opened += 1
        if self.admin is not None:
            self.admin.sent.append(events.EVENTS_ROUTE)
        opening = self.openings.pop(0) if len(self.openings) > 1 else self.openings[0]
        if isinstance(opening, BaseException):
            raise opening
        return self.send(*opening, deadline)

    def send(self, states, ending, deadline):
        """Yields each of STATES as a state event, then ends where ENDING is STREAM_ENDS, and where it is STREAM_HOLDS
        raises events.EventsTimedOut, once DEADLINE has passed where UNTIL_DEADLINE."""
        for state in states:
            yield events.STATE_EVENT, state
        if ending == STREAM_HOLDS:
            if self.until_deadline:
                time.sleep(max(0.0, deadline - time.monotonic()))
            raise events.EventsTimedOut("no event came before the deadline")


class QuickWaits(unittest.TestCase):
    """Shortens checks' waits for the state for a test, and puts them back after. The lease is not extended, as the
    tests hold none; LeaseTest extends a real one."""

    def setUp(self):
        self.stand_in_admin = None
        for module, name, value in ((checks, "extend_lease", lambda host, who: None),
                                    (checks, "OFF_STATE_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "RUN_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "PANEL_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "OFF_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "START_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "QUIET_POLL_SECONDS", QUICK_POLL_SECONDS),
                                    (checks, "QUIET_WAIT_SECONDS", QUICK_SECONDS),
                                    (testloop, "POLL_SECONDS", QUICK_POLL_SECONDS),
                                    (testloop, "STATUS_POLL_SECONDS", QUICK_POLL_SECONDS)):
            quick = unittest.mock.patch.object(module, name, value)
            quick.start()
            self.addCleanup(quick.stop)

    def admin(self, states, action=None):
        """Has testloop.request() answered by a StandInAdmin of STATES and ACTION for the rest of the test, and returns
        it."""
        self.stand_in_admin = StandInAdmin(states, action)
        patched = unittest.mock.patch.object(testloop, "request", self.stand_in_admin)
        patched.start()
        self.addCleanup(patched.stop)
        return self.stand_in_admin

    def stream(self, openings):
        """Has events.wait_for_state() read a StandInStream of OPENINGS for the rest of the test, whose openings show
        among the requests of the StandInAdmin that admin() made before, and returns the stand-in."""
        stand_in = StandInStream(openings, self.stand_in_admin)
        wait = events.wait_for_state
        patched = unittest.mock.patch.object(events, "wait_for_state",
                                             lambda host, condition, seconds: wait(host, condition, seconds, stand_in))
        patched.start()
        self.addCleanup(patched.stop)
        return stand_in


class MenuWaits(QuickWaits):
    """QuickWaits whose waits on the stream of state events, the waits for the Cockpit among them, read the stream of
    the StandInAdmin that admin() made last (StandInAdmin.stream()), so the structured state and the events go through
    one list of states, as the admin answers both from the same state."""

    def setUp(self):
        super().setUp()
        wait = events.wait_for_state
        patched = unittest.mock.patch.object(
            events, "wait_for_state",
            lambda host, condition, seconds: wait(host, condition, seconds, self.admin_stream))
        patched.start()
        self.addCleanup(patched.stop)

    def admin_stream(self, host, deadline):
        """The stream of the StandInAdmin that admin() made last, for HOST until DEADLINE."""
        return self.stand_in_admin.stream(host, deadline)


def picture(width=WIDTH, height=HEIGHT, fill=BACKGROUND):
    """A binary PPM of WIDTH by HEIGHT pixels of FILL, as a bytearray of its pixels and its header."""
    return bytearray(b"P6\n%d %d\n255\n" % (width, height) + fill * (width * height))


def header_length(ppm):
    """The bytes of the header of the binary PPM PPM, which the pixels follow."""
    return len(b"\n".join(bytes(ppm).split(b"\n", 3)[:3])) + 1


# The black bar the pointer tests draw, wide and tall enough to hold an arrow anywhere near its target, in pixels: its
# left and top, its width and its rows.
BAR_LEFT = 100
BAR_TOP = 40
BAR_WIDTH = 400
BAR_ROWS = 100
# The arrow the pointer tests draw, a white outline of this size, in pixels, and how far above and left of the target
# the first move lands it: `10` across and `7` down, more than the slack allows down (checks.POINTER_SLACK), and the
# arrow stays inside the box left out around its old tip (checks.POINTER_REACH_AFTER) when it is moved to the target.
ARROW_WIDTH = 8
ARROW_HEIGHT = 12
ARROW_OFF_ACROSS = 10
ARROW_OFF_DOWN = 7


def arrow(ppm, tip):
    """A copy of PPM, made by picture(), with an outline of white of ARROW_WIDTH by ARROW_HEIGHT pixels, black inside,
    whose top left is TIP, (left, top)."""
    left, top = tip
    outlined = bytearray(ppm)
    paint(outlined, left, top, left + ARROW_WIDTH, top + ARROW_HEIGHT, WHITE)
    return paint(outlined, left + 1, top + 1, left + ARROW_WIDTH - 1, top + ARROW_HEIGHT - 1, checks.BLACK)


def paint(ppm, left, top, right, bottom, colour):
    """Paints the box LEFT, TOP to RIGHT, BOTTOM (both excluded) of PPM, made by picture(), in COLOUR."""
    width, _, _ = screens.picture(bytes(ppm))
    start = header_length(ppm)
    for row in range(top, bottom):
        offset = start + (row * width + left) * checks.PIXEL_BYTES
        ppm[offset:offset + (right - left) * checks.PIXEL_BYTES] = colour * (right - left)
    return ppm


class StreamTest(unittest.TestCase):
    """The cores' load is read from the stream's data lines and averaged per core."""

    def test_only_data_lines_with_a_list_of_cores_count(self):
        lines = [
            "event: cores",
            'data: {"cores":[0.0,100.0,97.8,0.0]}',
            "",
            "event: rest",
            'data: {"model":"Raspberry Pi 4","load":{"one":1.0,"cores":4}}',
            'data: {"cores":null}',
            "data: not json",
            'data: {"cores":[2.0,90.0,95.0,1.0]}',
        ]
        self.assertEqual(checks.core_readings(lines), [[0.0, 100.0, 97.8, 0.0], [2.0, 90.0, 95.0, 1.0]])

    def test_each_core_is_averaged_over_the_readings(self):
        self.assertEqual(checks.mean_loads([[0.0, 100.0], [2.0, 90.0]]), [1.0, 95.0])
        self.assertEqual(checks.mean_loads([]), [])

    def test_the_loads_are_printed_with_one_place(self):
        self.assertEqual(checks.loads_text([0.0, 99.96, 1.04, 0.0]), "0.0 100.0 1.0 0.0")
        self.assertEqual(checks.loads_text([]), "none")


class CardCoreTest(unittest.TestCase):
    """The core that writes the log file has to rest in the cores check (require_card_core_rests())."""

    # The cores' load a Pi 5 showed at rest with a log that took its queue's lock at each look (#576): core 3 at 74.9 %.
    SPINNING = [1.1, 29.2, 0.3, 74.9]
    # The same with a card core that rests between its events.
    RESTING = [1.1, 29.2, 0.3, 1.5]
    # The card core a header in a test tree defines, and the definition, as pi_cores.hpp writes it.
    HEADER_CARD_CORE = 3
    CARD_CORE_DEFINITION = "inline constexpr std::size_t kCardCore = %d;\n"

    def write_tree(self, root):
        """Writes the cores' header with HEADER_CARD_CORE under ROOT."""
        write_header(root, checks.CORES_HEADER, self.CARD_CORE_DEFINITION % self.HEADER_CARD_CORE)

    def test_the_card_core_is_the_one_the_header_defines(self):
        self.assertLess(checks.card_core(), len(self.SPINNING))
        with tempfile.TemporaryDirectory() as root:
            self.write_tree(root)
            self.assertEqual(checks.card_core(root), self.HEADER_CARD_CORE)

    def test_a_card_core_that_spins_fails(self):
        with tempfile.TemporaryDirectory() as root:
            self.write_tree(root)
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.require_card_core_rests(self.SPINNING, root)
            self.assertIn("core 3", str(raised.exception))
            self.assertIn("74.9 %", str(raised.exception))

    def test_a_resting_card_core_holds(self):
        with tempfile.TemporaryDirectory() as root:
            self.write_tree(root)
            self.assertIsNone(checks.require_card_core_rests(self.RESTING, root))

    def test_loads_without_the_card_core_fail(self):
        with tempfile.TemporaryDirectory() as root:
            self.write_tree(root)
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.require_card_core_rests(self.RESTING[:self.HEADER_CARD_CORE], root)
            self.assertIn("none for core 3", str(raised.exception))


class SharesTest(unittest.TestCase):
    """NeXTSTEP's speed and the i860's share between two readings of the state, with the figures TestShares in
    emulator/previous/machine/machine_test.cpp gives SharesBetween(), and the readings that do not measure."""

    BEFORE = speed_state(BEFORE_MICROSECONDS, BEFORE_M68K, BEFORE_I860)

    def test_each_counter_is_measured_against_its_own_clock(self):
        speed, i860 = checks.shares_between(self.BEFORE, speed_state(AFTER_MICROSECONDS, AFTER_M68K, AFTER_I860))
        self.assertEqual((checks.percent(speed), checks.percent(i860)), (20, 50))
        self.assertEqual(checks.speed_text((speed, i860)), "speed 20%, i860 50%")

    def test_no_i860_share_without_a_board_in_the_later_reading(self):
        shares = checks.shares_between(self.BEFORE, speed_state(AFTER_MICROSECONDS, AFTER_M68K))
        self.assertIsNone(shares[1])
        self.assertEqual(checks.speed_text(shares), "speed 20%")

    def test_a_board_the_earlier_reading_had_not_counts_from_0(self):
        _, i860 = checks.shares_between(speed_state(BEFORE_MICROSECONDS, BEFORE_M68K),
                                        speed_state(AFTER_MICROSECONDS, AFTER_M68K, NEW_BOARD_I860))
        self.assertEqual(checks.percent(i860), 10)

    def test_readings_across_a_restart_are_refused(self):
        refused = {
            "the NeXT started again": speed_state(AFTER_MICROSECONDS, AFTER_M68K, AFTER_I860, STARTS_AGAIN),
            "the m68k's counter started again": speed_state(AFTER_MICROSECONDS, RESTARTED_M68K, AFTER_I860),
            "the i860's counter started again": speed_state(AFTER_MICROSECONDS, AFTER_M68K, BEFORE_I860 - 1),
            "the Pi started again": speed_state(BEFORE_MICROSECONDS - 1, AFTER_M68K, AFTER_I860),
            "no time passed": speed_state(BEFORE_MICROSECONDS, AFTER_M68K, AFTER_I860),
        }
        for case, after in refused.items():
            with self.subTest(case=case), self.assertRaises(checks.CheckFailed):
                checks.shares_between(self.BEFORE, after)

    def test_a_state_without_a_reading_is_refused(self):
        without = next_state()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.shares_between(without, self.BEFORE)
        self.assertIn("has not run yet", str(raised.exception))
        del without[checks.SPEED_MEMBER]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.shares_between(self.BEFORE, without)
        self.assertIn("gives none", str(raised.exception))

    def test_a_share_is_rounded_as_the_log_rounds_it(self):
        # As Percent() in machine_test.cpp, and a half that Python's round() would take down to the even 12.
        self.assertEqual([checks.percent(share) for share in (1.0, 0.0, 0.336, 0.334, 0.125)], [100, 0, 34, 33, 13])


class MenuTest(MenuWaits):
    """The menu check presses F12 once each way and waits on the state events until they say the menu shows or
    closed."""

    def test_the_wait_ends_once_an_event_says_the_menu_shows(self):
        admin = self.admin([next_state(), next_state(), next_state(menu=True)])
        checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertEqual(admin.sent, [events.EVENTS_ROUTE])

    def test_a_menu_that_does_not_show_fails_at_the_deadline(self):
        self.admin([next_state()])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not show", str(raised.exception))

    def test_an_event_that_does_not_say_fails_at_once(self):
        without = next_state()
        del without[checks.MENU_MEMBER]
        admin = self.admin([without])
        with self.assertRaises(checks.CheckFailed):
            checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertEqual(admin.sent, [events.EVENTS_ROUTE])

    def test_the_check_opens_and_closes_the_menu_with_one_f12_each(self):
        self.admin([next_state(), next_state(menu=True), next_state(menu=False)])
        with unittest.mock.patch.object(testloop, "key") as pressed, \
                unittest.mock.patch.object(checks, "read_cores", return_value=[0.0, 100.0]), \
                unittest.mock.patch.object(checks, "cooling_text", return_value=COOLING_CLAUSE):
            text = checks.check_menu(PI)
        self.assertEqual([call.args[1] for call in pressed.call_args_list], [testloop.USAGE_F12] * 2)
        self.assertEqual(text, "open: cores 0.0 100.0; closed: cores 0.0 100.0; %s" % COOLING_CLAUSE)

    def test_the_check_presses_nothing_where_the_next_does_not_run_in_nextstep(self):
        for state in (next_state(menu=True), SWITCHED_OFF):
            self.admin([state])
            with self.subTest(state=state), unittest.mock.patch.object(testloop, "key") as pressed:
                with self.assertRaises(checks.CheckFailed):
                    checks.check_menu(PI)
                pressed.assert_not_called()


class BoinkTest(unittest.TestCase):
    """The boink check opens BackSpace.app, selected by its name in the Demos folder on the File Viewer's shelf, with
    File > Open, and lets
    NeXTSTEP's Command go wherever its key's request fails."""

    # The title bar of the File Viewer in the stand-ins' home screenshot, as title_bar() finds it.
    BAR = (446, 119, 594)
    # The settled screen after the second click on the shelf, before the name is typed.
    UNNAMED = b"unnamed"
    # A screenshot that shows BackSpace.app selected.
    SELECTED = b"selected"

    def open(self, pictures, steps):
        """Runs open_backspace() where the screenshots after the home one are PICTURES, an iterable, every picture is
        its name and two pictures differ where their names do, and the settled screen is UNNAMED. Each screenshot,
        typed text and click target is appended to STEPS, a list, in its order."""
        def shot(host):
            picture = next(pictures)
            steps.append(picture)
            return picture

        def clicked(host, target, folder):
            steps.append(target)

        with unittest.mock.patch.object(checks, "move"), \
                unittest.mock.patch.object(testloop, "screenshot", side_effect=shot), \
                unittest.mock.patch.object(checks, "title_bar", return_value=self.BAR), \
                unittest.mock.patch.object(checks, "click_on_workspace", side_effect=clicked), \
                unittest.mock.patch.object(checks, "settled_screenshot", return_value=self.UNNAMED), \
                unittest.mock.patch.object(testloop, "type_text", side_effect=lambda host, text: steps.append(text)), \
                unittest.mock.patch.object(checks, "SELECTION_WAIT_SECONDS", QUICK_SECONDS), \
                unittest.mock.patch.object(checks.time, "sleep"), \
                unittest.mock.patch.object(checks, "screen_only", side_effect=lambda picture: picture), \
                unittest.mock.patch.object(checks, "differences",
                                           lambda first, second, folder, masks=(): (int(first != second), None)):
            checks.open_backspace(PI, "folder")

    def test_backspace_is_opened_by_the_shelf_its_name_and_file_open(self):
        steps = []
        self.open(iter([b"home", self.UNNAMED, self.SELECTED, b"first", b"second"]), steps)
        shelf = (self.BAR[0] + checks.DEMOS_SHELF_OFFSET[0], self.BAR[1] + checks.DEMOS_SHELF_OFFSET[1])
        self.assertEqual(steps, [b"home", shelf, shelf, checks.BACKSPACE_NAME, self.UNNAMED, self.SELECTED,
                                 checks.WORKSPACE_FILE_ITEM, checks.FILE_OPEN_ITEM, b"first", b"second"])

    def test_file_open_waits_until_the_typed_name_shows_its_selection(self):
        steps = []
        self.open(iter([b"home"] + [self.UNNAMED] * 5 + [self.SELECTED, b"first", b"second"]), steps)
        self.assertEqual(steps.index(checks.WORKSPACE_FILE_ITEM), steps.index(self.SELECTED) + 1)

    def test_a_typed_name_that_selects_nothing_fails_before_file_open(self):
        steps = []
        with self.assertRaises(checks.CheckFailed) as raised:
            self.open(itertools.chain([b"home"], itertools.repeat(self.UNNAMED)), steps)
        self.assertIn("selected by its typed name did not show", str(raised.exception))
        self.assertNotIn(checks.WORKSPACE_FILE_ITEM, steps)

    def test_a_still_screen_after_the_open_fails(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.open(iter([b"home", self.SELECTED, b"same", b"same"]), [])
        self.assertIn("stands still", str(raised.exception))

    def test_the_file_menu_shows_where_its_title_bar_is_black(self):
        width, height = 220, 20
        grey = b"\x80\x80\x80"
        rows = [bytearray(grey * width) for _ in range(height)]
        shown_rows = [bytearray(row) for row in rows]
        title = shown_rows[checks.FILE_MENU_TITLE_ROW]
        first, last = checks.FILE_MENU_TITLE_COLUMNS
        title[first * checks.PIXEL_BYTES:last * checks.PIXEL_BYTES] = checks.BLACK * (last - first)
        header = b"P6\n%d %d\n255\n" % (width, height)
        self.assertTrue(checks.file_menu_shown(header + b"".join(shown_rows)))
        self.assertFalse(checks.file_menu_shown(header + b"".join(rows)))

    def test_command_is_let_go_where_the_letter_fails(self):
        with unittest.mock.patch.object(testloop, "key") as pressed, \
                unittest.mock.patch.object(testloop, "type_text", side_effect=testloop.TestLoopError("gone")):
            with self.assertRaises(testloop.TestLoopError):
                checks.command_key(PI, checks.QUIT_LETTER)
        self.assertEqual([call.args[1:] for call in pressed.call_args_list],
                         [(checks.USAGE_LEFT_GUI, testloop.KEY_PRESSED), (checks.USAGE_LEFT_GUI, testloop.KEY_RELEASED)])


class FanSettingsTest(unittest.TestCase):
    """The menu check reads the fan's settings from the settings file as the Cooling panel shows them, turns them one
    step, and knows the keys between two of them; its settings and values are the ones settings.h defines."""

    def test_no_settings_are_the_defaults(self):
        self.assertEqual(checks.shown_fan(b"# Previously\r\nadmin=1\r\n"),
                         checks.Fan(checks.FAN_HOLD, checks.FAN_TARGET_DEFAULT, checks.FAN_ON_TEMP_DEFAULT))

    def test_the_file_s_settings_are_shown_at_the_nearer_step(self):
        cases = {b"fan=hold\r\nfan_target=70\r\nfan_on_temp=75\r\n": checks.Fan(checks.FAN_HOLD, 70, 75),
                 b" fan = onoff \nfan_target=48\nfan_on_temp=62\n": checks.Fan(checks.FAN_ON_OFF, 50, 60),
                 b"fan=onoff\r\nfan_on_temp=63": checks.Fan(checks.FAN_ON_OFF, checks.FAN_TARGET_DEFAULT, 65),
                 b"fan=fast\r\nfan_target=85\r\nfan_on_temp=85\r\n":
                     checks.Fan(checks.FAN_HOLD, checks.FAN_TARGET_DEFAULT, checks.FAN_ON_TEMP_DEFAULT),
                 b"fan_on_temp=+70\r\n": checks.Fan(checks.FAN_HOLD, checks.FAN_TARGET_DEFAULT, checks.FAN_ON_TEMP_DEFAULT),
                 b"fan=onoff\r\n#fan=hold\r\nfan=hold\r\nfan=onoff\r\n":
                     checks.Fan(checks.FAN_ON_OFF, checks.FAN_TARGET_DEFAULT, checks.FAN_ON_TEMP_DEFAULT)}
        for text, fan in cases.items():
            with self.subTest(text=text):
                self.assertEqual(checks.shown_fan(text), fan)

    def test_the_older_modes_read_as_the_panel_shows_them(self):
        self.assertEqual(checks.shown_fan(b"fan=interval\r\nfan_on_temp=70\r\n"),
                         checks.Fan(checks.FAN_ON_OFF, checks.FAN_TARGET_DEFAULT, 70))
        self.assertEqual(checks.shown_fan(b"fan=continuous\r\nfan_on_temp=70\r\n"), checks.Fan(checks.FAN_HOLD, 70, 70))
        self.assertEqual(checks.shown_fan(b"fan=continuous\r\nfan_target=45\r\nfan_on_temp=70\r\n"),
                         checks.Fan(checks.FAN_HOLD, 45, 70))

    def test_a_turn_takes_the_other_mode_and_its_next_temperature(self):
        self.assertEqual(checks.turned_fan(checks.Fan(checks.FAN_HOLD, 55, 60)), checks.Fan(checks.FAN_ON_OFF, 55, 65))
        self.assertEqual(checks.turned_fan(checks.Fan(checks.FAN_ON_OFF, 55, 60)), checks.Fan(checks.FAN_HOLD, 60, 60))
        self.assertEqual(checks.turned_fan(checks.Fan(checks.FAN_ON_OFF, checks.FAN_TEMP_MAX, 60)),
                         checks.Fan(checks.FAN_HOLD, checks.FAN_TEMP_MAX - checks.FAN_TEMP_STEP, 60))

    def test_the_keys_set_the_mode_s_slider_back_choose_the_mode_and_step_its_slider(self):
        hold, on_off = checks.Fan(checks.FAN_HOLD, 55, 60), checks.Fan(checks.FAN_ON_OFF, 55, 70)
        self.assertEqual(checks.keys_to_fan(hold, on_off),
                         [testloop.USAGE_TAB, testloop.USAGE_TAB, testloop.USAGE_DOWN, testloop.USAGE_TAB,
                          testloop.USAGE_RIGHT, testloop.USAGE_RIGHT])
        self.assertEqual(checks.keys_to_fan(on_off, hold),
                         [testloop.USAGE_TAB, testloop.USAGE_LEFT, testloop.USAGE_LEFT, testloop.USAGE_TAB,
                          testloop.USAGE_TAB, testloop.USAGE_UP, testloop.USAGE_TAB])
        self.assertEqual(checks.keys_to_fan(hold, hold._replace(target=45)),
                         [testloop.USAGE_TAB, testloop.USAGE_LEFT, testloop.USAGE_LEFT, testloop.USAGE_TAB,
                          testloop.USAGE_UP, testloop.USAGE_TAB])

    def test_the_keys_to_cooling_go_up_from_hide_and_open_it(self):
        self.assertEqual(checks.keys_to_cooling(),
                         [testloop.USAGE_UP] * testloop.UPS_TO_COOLING + [testloop.USAGE_RETURN])

    def test_the_settings_are_the_headers(self):
        with open(SETTINGS_HEADER, encoding="utf-8") as header:
            text = header.read()
        for macro, value in FAN_DEFINITIONS:
            with self.subTest(macro=macro):
                found = re.search(r"#define %s (\S+)" % macro, text)
                self.assertIsNotNone(found, "%s is defined in %s" % (macro, SETTINGS_HEADER))
                self.assertEqual(found.group(1), value)


class CoolingTest(unittest.TestCase):
    """The menu check's Cooling panel: turned one step and back on a board with a fan connector, left alone on any
    other, and the Pi's own settings file put back in every case. The Pi is played by stand-ins: turn_fan() returns the
    next of TURNED, and the settings route returns ORIGINAL."""

    ORIGINAL = b"admin=1\r\n"
    TURNED = b"admin=1\r\nfan=onoff\r\nfan_target=55\r\nfan_on_temp=65\r\nfan_off_temp=60\r\n"
    BACK = b"admin=1\r\nfan=hold\r\nfan_target=55\r\nfan_on_temp=60\r\nfan_off_temp=55\r\n"

    def setUp(self):
        self.calls = []
        self.model = FAN_MODEL
        self.files = [self.TURNED, self.BACK]

        def request(host, path, data=None, method="GET", **options):
            self.calls.append((method, path, data))
            return b"{}" if method == "POST" else self.ORIGINAL

        def turn_fan(host, usages):
            self.calls.append(("turn", usages))
            turned = self.files.pop(0)
            if isinstance(turned, Exception):
                raise turned
            return turned

        for module, name, value in (
                (testloop, "request", request),
                (testloop, "status", lambda host: {"model": self.model}),
                (checks, "turn_fan", turn_fan),
                (checks, "menu_closed", lambda host: "the Cockpit was closed"),
                (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def turns(self):
        """The keys of each turn, in their order."""
        return [call[1] for call in self.calls if call[0] == "turn"]

    def test_a_fan_board_turns_the_settings_one_step_and_back(self):
        text = checks.cooling_text(PI)
        self.assertEqual(text, "Cooling... on a %s set fan=onoff fan_on_temp=65 and fan=hold fan_target=55 "
                               "again" % FAN_MODEL)
        default, turned = checks.Fan(checks.FAN_HOLD, 55, 60), checks.Fan(checks.FAN_ON_OFF, 55, 65)
        self.assertEqual(self.turns(), [checks.keys_to_fan(default, turned), checks.keys_to_fan(turned, default)])
        self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))

    def test_a_setting_the_file_does_not_say_fails_and_the_file_goes_back(self):
        self.files = [self.BACK, self.BACK]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.cooling_text(PI)
        self.assertIn("rather than fan=onoff fan_on_temp=65", str(raised.exception))
        self.assertIn("the Cockpit was closed", str(raised.exception))
        self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))

    def test_a_step_that_fails_closes_the_menu_and_the_file_goes_back(self):
        self.files = [testloop.TestLoopError("the Cockpit did not close")]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.cooling_text(PI)
        self.assertIn("did not close; the Cockpit was closed", str(raised.exception))
        self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))

    def test_a_board_without_a_fan_connector_keeps_the_mode(self):
        for model in (NO_FAN_MODEL, NO_FAN_LITE_MODEL):
            self.model, self.files, self.calls = model, [self.ORIGINAL], []
            with self.subTest(model=model):
                self.assertEqual(checks.cooling_text(PI), "no Cooling... on a %s" % model)
                self.assertEqual(self.turns(), [[testloop.USAGE_DOWN]])
                self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))

    def test_a_board_without_a_fan_connector_whose_mode_turns_fails(self):
        self.model, self.files = NO_FAN_MODEL, [self.TURNED]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.cooling_text(PI)
        self.assertIn("has no fan connector", str(raised.exception))
        self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))


class ToneKeysTest(unittest.TestCase):
    """The tone check goes from the Cockpit shown alone down to Sound..., opens it and tabs to a tone's button, and
    from one button to the next with the Tabs between them."""

    def test_from_the_menu_alone_the_keys_go_down_to_sound_open_it_and_tab_to_the_button(self):
        self.assertEqual(checks.keys_to_tone(testloop.TABS_TO_NEXT_TONE),
                         [testloop.USAGE_DOWN] * testloop.downs_to(testloop.ENTRY_SOUND) + [testloop.USAGE_RETURN]
                         + [testloop.USAGE_TAB] * testloop.TABS_TO_NEXT_TONE)

    def test_from_one_button_the_keys_are_the_tabs_to_the_next(self):
        self.assertEqual(checks.keys_to_tone(testloop.TABS_TO_TEST_TONE, testloop.TABS_TO_NEXT_TONE),
                         [testloop.USAGE_TAB] * (testloop.TABS_TO_TEST_TONE - testloop.TABS_TO_NEXT_TONE))
        self.assertEqual(checks.keys_to_tone(testloop.TABS_TO_NEXT_TONE, testloop.TABS_TO_NEXT_TONE), [])

    def test_the_tones_are_played_in_the_order_tab_walks_to_their_buttons(self):
        # keys_to_tone() tabs forward only, from one button to the next.
        tabs = [tone.tabs for tone in checks.TONES]
        self.assertEqual(tabs, sorted(tabs))


class ToneLogTest(unittest.TestCase):
    """The tone check counts each tone's lines in the Pi's log, reads from it the output the sound plays on, and reads
    the tone's length from its header."""

    def test_each_tone_counts_only_its_own_lines(self):
        log = log_text(OTHER_LINE, NEXT_TONE_LINE, HDMI_OUTPUT_LINE, TEST_TONE_LINE, TEST_TONE_LINE)
        self.assertEqual(checks.tone_lines(log, True), 1)
        self.assertEqual(checks.tone_lines(log, False), 2)
        self.assertEqual(checks.tone_lines(log_text(OTHER_LINE, HDMI_OUTPUT_LINE), False), 0)

    def test_the_output_is_the_last_one_the_sound_started(self):
        log = log_text(HDMI_OUTPUT_LINE, USB_OUTPUT_LINE, TEST_TONE_LINE)
        self.assertEqual(checks.output_in_use(log), USB_OUTPUT)
        self.assertEqual(checks.output_in_use(log + log_text(USB_REMOVED_LINE, HDMI_OUTPUT_LINE)), HDMI_OUTPUT)

    def test_a_log_without_an_output_says_so(self):
        self.assertEqual(checks.output_in_use(log_text(OTHER_LINE, NEXT_TONE_LINE, USB_REMOVED_LINE)), checks.NO_OUTPUT)

    def test_the_length_is_the_one_the_header_defines(self):
        self.assertGreater(checks.tone_seconds(), 0)
        with tempfile.TemporaryDirectory() as root:
            write_header(root, checks.TONE_HEADER, TONE_LENGTH_DEFINITION % HEADER_TONE_SECONDS)
            self.assertEqual(checks.tone_seconds(root), HEADER_TONE_SECONDS)

    def test_a_header_that_is_missing_or_defines_no_length_fails(self):
        with tempfile.TemporaryDirectory() as root:
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.tone_seconds(root)
            self.assertIn("could not be read", str(raised.exception))
            write_header(root, checks.TONE_HEADER, log_text(OTHER_LINE))
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.tone_seconds(root)
            self.assertIn("does not define", str(raised.exception))


def write_header(root, header, text):
    """Writes TEXT as HEADER under ROOT, its folders made first."""
    path = os.path.join(root, header)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as header_file:
        header_file.write(text)


class HeaderNumberTest(unittest.TestCase):
    """The numbers header_number() and power_off_answer_seconds() read from a tree's headers."""

    def test_an_unsigned_and_a_double_are_read(self):
        with tempfile.TemporaryDirectory() as root:
            write_header(root, checks.KIOSK_HEADER, KIOSK_DEFINITION % HEADER_BOOTED_AFTER_SECONDS)
            write_header(root, checks.NEXT_SHUTDOWN_HEADER, SHUTDOWN_DEFINITION % HEADER_SHUTDOWN_SECONDS)
            self.assertEqual(checks.header_number(checks.KIOSK_HEADER, checks.BOOTED_AFTER_NAME, root),
                             HEADER_BOOTED_AFTER_SECONDS)
            self.assertEqual(checks.header_number(checks.NEXT_SHUTDOWN_HEADER, checks.SHUTDOWN_WAIT_NAME, root),
                             HEADER_SHUTDOWN_SECONDS)

    def test_the_poweroff_wait_is_both_numbers_and_the_margin(self):
        with tempfile.TemporaryDirectory() as root:
            write_header(root, checks.KIOSK_HEADER, KIOSK_DEFINITION % HEADER_BOOTED_AFTER_SECONDS)
            write_header(root, checks.NEXT_SHUTDOWN_HEADER, SHUTDOWN_DEFINITION % HEADER_SHUTDOWN_SECONDS)
            self.assertEqual(checks.power_off_answer_seconds(root), HEADER_BOOTED_AFTER_SECONDS
                             + HEADER_SHUTDOWN_SECONDS + checks.POWER_OFF_ANSWER_MARGIN_SECONDS)

    def test_a_name_that_only_begins_the_same_is_not_read(self):
        with tempfile.TemporaryDirectory() as root:
            write_header(root, checks.KIOSK_HEADER, KIOSK_DEFINITION.replace(
                checks.BOOTED_AFTER_NAME, checks.BOOTED_AFTER_NAME + "Max") % HEADER_BOOTED_AFTER_SECONDS)
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.header_number(checks.KIOSK_HEADER, checks.BOOTED_AFTER_NAME, root)
            self.assertIn("does not define", str(raised.exception))


class ToneHeldTest(unittest.TestCase):
    """A tone holds where its line came once, the picture came within its length, and the picture changed; each
    failure names the folder of the pictures."""

    TONE = checks.TONES[0]

    def fails(self, added=1, seconds=PICTURE_SECONDS, changed=POINTER_PIXELS):
        """The message require_tone_held() fails with for ADDED new lines, a picture SECONDS after Space and CHANGED
        pixels, the others as a tone that holds has them."""
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.require_tone_held(self.TONE, added, seconds, TONE_SECONDS, changed, PICTURES_FOLDER)
        message = str(raised.exception)
        self.assertIn(self.TONE.label, message)
        self.assertIn(PICTURES_FOLDER, message)
        return message

    def test_a_tone_that_began_with_a_picture_in_time_that_changed_holds(self):
        checks.require_tone_held(self.TONE, 1, PICTURE_SECONDS, TONE_SECONDS, POINTER_PIXELS, PICTURES_FOLDER)

    def test_a_picture_at_the_tones_end_holds_and_one_after_it_fails(self):
        checks.require_tone_held(self.TONE, 1, TONE_SECONDS, TONE_SECONDS, POINTER_PIXELS, PICTURES_FOLDER)
        self.assertIn("later than the tone's %d s" % TONE_SECONDS,
                      self.fails(seconds=TONE_SECONDS + LATE_PICTURE_SECONDS))

    def test_a_tone_whose_line_is_missing_or_came_twice_fails(self):
        for added in (0, 2):
            with self.subTest(added=added):
                self.assertIn("%d new lines" % added, self.fails(added=added))

    def test_a_picture_that_did_not_change_fails(self):
        self.assertIn("did not follow the mouse", self.fails(changed=0))


class ToneCheckTest(MenuWaits):
    """The tone check opens the Cockpit alone, takes the pointer into its corner, goes down to Sound... and tabs to
    each tone's button, plays each with Space while it moves the pointer, and closes the menu. The structured state,
    the state events, the keys, the mouse, the screenshots, the log and the comparison of the pictures are played by stand-ins, which note
    in the StandInAdmin's SENT what was asked, in order. The log holds a line of each tone whose Space was pressed,
    where LOGS_TONES, and the pictures differ in CHANGED pixels."""

    # The states the menu goes through: no menu before, shown after F12, closed after the Escapes, shown alone after
    # F12, and closed after the last F12.
    STATES = [next_state(), next_state(menu=True), next_state(), next_state(menu=True), next_state()]

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        self.logs_tones = True
        self.changed = POINTER_PIXELS
        self.length = QUICK_SECONDS
        self.sent = self.admin(self.STATES).sent
        for module, name, value in ((testloop, "key", self.stand_in_admin.key),
                                    (testloop, "mouse", self.mouse),
                                    (testloop, "screenshot", lambda host: self.noted(SCREENSHOT)),
                                    (testloop, "log_since_start", self.log),
                                    (checks, "settled_screenshot", lambda host, folder: self.noted(SETTLED_SCREENSHOT)),
                                    (checks, "screen_only", lambda ppm: ppm),
                                    (checks, "differences", self.differences),
                                    (checks, "tone_seconds", lambda: self.length),
                                    (tempfile, "tempdir", self.folder)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def noted(self, what):
        """Notes WHAT in SENT and returns it as the picture asked for."""
        self.sent.append(what)
        return what

    def mouse(self, host, dx, dy, buttons):
        """testloop.mouse() as the admin takes it: notes the move by DX, DY with BUTTONS in SENT."""
        self.sent.append((dx, dy, buttons))

    def log(self, host):
        """The Pi's log since its start: the output HDMI1 started, and, where LOGS_TONES, a line of each of the tones
        whose Space SENT holds, in the order of checks.TONES."""
        self.sent.append(LOG_READ)
        played = checks.TONES[:self.sent.count(testloop.USAGE_SPACE)] if self.logs_tones else ()
        return log_text(HDMI_OUTPUT_LINE, *(TONE_LINES[tone.next_way] for tone in played))

    def differences(self, first, second, folder, masks=()):
        """checks.differences() of pictures that differ in CHANGED pixels within POINTER_BOX, or in none."""
        return self.changed, POINTER_BOX if self.changed else None

    def tone_steps(self):
        """What play_tone() asks for, in order, for one tone."""
        return [SETTLED_SCREENSHOT, LOG_READ, testloop.USAGE_SPACE, (checks.TONE_MOVE_UNITS, 0, checks.NO_BUTTON),
                SCREENSHOT, (-checks.TONE_MOVE_UNITS, 0, checks.NO_BUTTON), LOG_READ]

    def test_the_menu_is_opened_alone_each_tone_played_while_the_pointer_moves_and_the_menu_closed(self):
        text = checks.check_tone(PI)
        state = testloop.SYSTEM_STATE_ROUTE
        waited = events.EVENTS_ROUTE
        first, second = checks.TONES
        self.assertEqual(self.sent, [state, testloop.USAGE_F12, waited, testloop.USAGE_ESCAPE, state, testloop.USAGE_F12,
                                     waited, (-checks.HOME_DISTANCE, -checks.HOME_DISTANCE, checks.NO_BUTTON)]
                         + checks.keys_to_tone(first.tabs) + self.tone_steps()
                         + checks.keys_to_tone(second.tabs, first.tabs) + self.tone_steps()
                         + [testloop.USAGE_F12, waited])
        for tone in checks.TONES:
            self.assertIn("%s on %s: %d pixels changed within %s" % (tone.label, HDMI_OUTPUT, POINTER_PIXELS, POINTER_BOX),
                          text)
        self.assertEqual(os.listdir(self.folder), [])

    def failure(self):
        """The message check_tone() fails with where the menu shows until the F12 after the failure closes it, which
        SENT has to end with, and the folder of its pictures has to be kept."""
        self.admin(self.STATES[:-1] + [next_state(menu=True), next_state()])
        self.sent = self.stand_in_admin.sent
        with unittest.mock.patch.object(testloop, "key", self.stand_in_admin.key), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_tone(PI)
        message = str(raised.exception)
        self.assertEqual(self.sent[-2:], [testloop.USAGE_F12, events.EVENTS_ROUTE])
        self.assertTrue(message.endswith("; the Cockpit was closed"), message)
        (kept,) = os.listdir(self.folder)
        self.assertIn(os.path.join(self.folder, kept), message)
        return message

    def test_a_pointer_that_does_not_move_fails_and_the_menu_is_closed(self):
        self.changed = 0
        self.assertIn("%s: the picture while the tone played is the one before Space" % checks.TONES[0].label,
                      self.failure())

    def test_a_tone_without_its_line_fails_and_the_menu_is_closed(self):
        self.logs_tones = False
        self.assertIn("0 new lines", self.failure())

    def test_a_late_picture_fails_and_the_menu_is_closed(self):
        self.length = EVERY_PICTURE_IS_LATE
        self.assertIn("later than the tone's", self.failure())

    def test_the_check_presses_nothing_where_the_next_does_not_run_in_nextstep(self):
        for state in (next_state(menu=True), SWITCHED_OFF):
            self.admin([state])
            with self.subTest(state=state), unittest.mock.patch.object(testloop, "key") as pressed:
                with self.assertRaises(checks.CheckFailed):
                    checks.check_tone(PI)
                pressed.assert_not_called()


class ArmBoostLinesTest(unittest.TestCase):
    """The arm-boost check reads and turns config.txt's one boost line and reads the ARM's clock from the start's log."""

    def test_the_one_boost_line_gives_its_value(self):
        self.assertEqual(checks.boost_value(BOOSTED_CONFIG), checks.SETTING_ON)
        self.assertEqual(checks.boost_value(UNBOOSTED_CONFIG), checks.SETTING_OFF)

    def test_no_boost_line_or_two_fail(self):
        for text in ("[pi4]\n", BOOSTED_CONFIG + UNBOOSTED_CONFIG, "[pi4]\n#arm_boost=1\n"):
            with self.subTest(text=text), self.assertRaises(checks.CheckFailed):
                checks.boost_value(text)

    def test_turning_the_line_changes_only_the_line(self):
        self.assertEqual(checks.with_boost(BOOSTED_CONFIG, checks.SETTING_OFF), UNBOOSTED_CONFIG)
        self.assertEqual(checks.with_boost(UNBOOSTED_CONFIG, checks.SETTING_ON), BOOSTED_CONFIG)

    def test_the_clock_is_the_last_one_the_log_names(self):
        with unittest.mock.patch.object(testloop, "log_since_start",
                                        lambda host: log_text(SLOW_CLOCK_LINE, OTHER_LINE, FAST_CLOCK_LINE)):
            clock = checks.cpu_clock(PI)
        self.assertEqual(clock, FAST_CLOCK)
        self.assertEqual(checks.clock_text(clock), "1800 MHz (600 to 1800 MHz)")

    def test_a_log_without_the_clock_fails(self):
        with unittest.mock.patch.object(testloop, "log_since_start", lambda host: log_text(OTHER_LINE)), \
                self.assertRaises(checks.CheckFailed):
            checks.cpu_clock(PI)


class ArmBoostCheckTest(unittest.TestCase):
    """The arm-boost check turns the switch off and on, starts the Pi after each, and compares the clocks; where a step
    fails, the card gets its own config.txt back. The card, the menu and the starts are played by stand-ins: the switch
    turns config.txt's line where WRITES, and a start runs the ARM at FAST_CLOCK with arm_boost=1 and at the clock of
    UNBOOSTED otherwise."""

    def setUp(self):
        self.config = BOOSTED_CONFIG
        self.clock = FAST_CLOCK
        self.writes = True
        self.unboosted = SLOW_CLOCK
        self.replaced = []
        self.steps = []
        for module, name, value in ((testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                                    (checks, "wait_for_workspace", lambda host, who: self.steps.append(WORKSPACE_STEP)),
                                    (testloop, "firmware_config", lambda host: self.config),
                                    (testloop, "replace_firmware_config", self.replace),
                                    (checks, "turn_arm_boost", self.turn),
                                    (checks, "restart_pi", self.restart),
                                    (checks, "cpu_clock", lambda host: self.clock),
                                    (checks, "menu_closed", lambda host: MENU_CLOSED),
                                    (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def replace(self, host, text):
        """testloop.replace_firmware_config(): the card holds TEXT, which REPLACED notes."""
        self.replaced.append(text)
        self.config = text

    def turn(self, host):
        """checks.turn_arm_boost(): the switch turns the boost line where WRITES, which STEPS notes."""
        self.steps.append(TURN_STEP)
        if self.writes:
            on = checks.boost_value(self.config) == checks.SETTING_ON
            self.config = checks.with_boost(self.config, checks.SETTING_OFF if on else checks.SETTING_ON)

    def restart(self, host, who, commit, shut_down):
        """checks.restart_pi(): the Pi starts with the clock its config.txt gives."""
        boosted = checks.boost_value(self.config) == checks.SETTING_ON
        self.clock = FAST_CLOCK if boosted else self.unboosted

    def test_the_clock_is_lower_without_the_boost_and_config_txt_ends_as_it_was(self):
        text = checks.check_arm_boost(PI, SESSION)
        self.assertEqual(text, "before: 1800 MHz (600 to 1800 MHz); with arm_boost=0: 1500 MHz (600 to 1500 MHz); "
                               "with arm_boost=1: 1800 MHz (600 to 1800 MHz)")
        self.assertEqual((self.config, self.replaced), (BOOSTED_CONFIG, []))

    def test_the_workspace_shows_before_the_switch_turns(self):
        checks.check_arm_boost(PI, SESSION)
        self.assertEqual(self.steps, [WORKSPACE_STEP, TURN_STEP, TURN_STEP])

    def test_a_switch_that_writes_nothing_fails_and_config_txt_is_as_it_was(self):
        self.writes = False
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_arm_boost(PI, SESSION)
        self.assertIn("config.txt is as it was", str(raised.exception))
        self.assertEqual(self.config, BOOSTED_CONFIG)

    def test_a_start_that_fails_puts_config_txt_back(self):
        def failing_restart(host, who, commit, shut_down):
            raise testloop.TestLoopError("the Pi did not come back")

        with unittest.mock.patch.object(checks, "restart_pi", failing_restart), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_arm_boost(PI, SESSION)
        self.assertIn("config.txt was put back", str(raised.exception))
        self.assertEqual((self.config, self.replaced), (BOOSTED_CONFIG, [BOOSTED_CONFIG]))

    def test_an_arm_no_slower_without_the_boost_fails(self):
        self.unboosted = FAST_CLOCK
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_arm_boost(PI, SESSION)
        self.assertIn("no slower", str(raised.exception))

    def test_a_config_txt_without_the_boost_is_left_alone(self):
        self.config = UNBOOSTED_CONFIG
        with unittest.mock.patch.object(checks, "turn_arm_boost") as turned, \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_arm_boost(PI, SESSION)
        turned.assert_not_called()
        self.assertIn("nothing changed", str(raised.exception))


# A previous.cfg with Variable Speed on and the cube's own clock, and the same with Variable Speed off.
REALTIME_CONFIG = b"[System]\nbRealtime = TRUE\nnCpuFreq = 25\n[Keyboard]\nbSwapCmdAlt = FALSE\n"
FIXED_CONFIG = b"[System]\nbRealtime = FALSE\nnCpuFreq = 25\n[Keyboard]\nbSwapCmdAlt = FALSE\n"
# The cube's own clock and the highest step a Pi 5 offers, in MHz, as previous.cfg writes them.
OWN_CLOCK = "25"
TOP_CLOCK = "80"


class CpuClockKeysTest(unittest.TestCase):
    """The keys of the cpu-clock check land on the CPU Clock slider once, whether the ARM's switch shows or not, and the
    file gets Variable Speed off with every other byte as it stood."""

    def test_shift_tab_and_the_arrows_come_twice(self):
        stepped = [checks.SHIFT_TAB] + [testloop.USAGE_DOWN] * checks.CPU_CLOCK_ARROWS
        self.assertEqual(checks.cpu_clock_keys(testloop.USAGE_DOWN),
                         testloop.keys_to_open(testloop.ENTRY_MACHINE) + stepped + stepped)

    def test_variable_speed_is_switched_off_and_nothing_else_changes(self):
        self.assertEqual(checks.with_fixed_speed(REALTIME_CONFIG), FIXED_CONFIG)
        self.assertEqual(checks.with_fixed_speed(FIXED_CONFIG), FIXED_CONFIG)

    def test_a_file_without_variable_speed_fails(self):
        with self.assertRaises(checks.CheckFailed):
            checks.with_fixed_speed(b"[System]\nnCpuFreq = 25\n")


class CpuClockCheckTest(unittest.TestCase):
    """The cpu-clock check takes the slider to Original, its highest step and back, and puts previous.cfg back. The
    card, the menu and the starts are played by stand-ins: a step to an end writes the end's clock where TOP, the
    highest step the Pi offers, lets the slider move, and the m68k runs at what the file says once the NeXT started."""

    def setUp(self):
        self.config = REALTIME_CONFIG
        self.top = TOP_CLOCK
        self.m68k = OWN_CLOCK
        self.started = []
        for module, name, value in ((testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                                    (testloop, "request", self.request),
                                    (checks, "wait_for_workspace", lambda host, who: None),
                                    (checks, "config_started", self.config_started),
                                    (checks, "step_cpu_clock", self.step),
                                    (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def request(self, host, route):
        """testloop.request(): the card's previous.cfg."""
        self.assertEqual(route, checks.EMULATOR_CONFIG_ROUTE)
        return self.config

    def config_started(self, host, who, commit, config):
        """checks.config_started(): the Pi starts with CONFIG, which STARTED notes."""
        self.started.append(config)
        self.config = config

    def step(self, host, who, arrow, before):
        """checks.step_cpu_clock(): the slider goes to Original or to TOP, the file says so, and the NeXT starts again
        where the clock changed."""
        clock = self.top if arrow == testloop.USAGE_DOWN else OWN_CLOCK
        self.config = re.sub(rb"nCpuFreq = \d+", b"nCpuFreq = " + clock.encode("ascii"), self.config)
        self.m68k = clock
        return clock, self.m68k, clock != before

    def test_the_highest_step_runs_faster_and_previous_cfg_ends_as_it_was(self):
        text = checks.check_cpu_clock(PI, SESSION)
        self.assertEqual(text, "Original: nCpuFreq 25, m68k 25 MHz; highest step: nCpuFreq 80, m68k 80 MHz; back at "
                               "Original: nCpuFreq 25, m68k 25 MHz; previous.cfg put back")
        self.assertEqual((self.config, self.started), (REALTIME_CONFIG, [FIXED_CONFIG, REALTIME_CONFIG]))

    def test_a_file_with_variable_speed_off_needs_no_start_of_the_pi(self):
        self.config = FIXED_CONFIG
        checks.check_cpu_clock(PI, SESSION)
        self.assertEqual((self.config, self.started), (FIXED_CONFIG, []))

    def test_a_pi_that_offers_original_alone_fails(self):
        self.top = OWN_CLOCK
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_cpu_clock(PI, SESSION)
        self.assertIn("does not run the m68k faster than Original", str(raised.exception))
        self.assertEqual(self.config, REALTIME_CONFIG)

    def test_a_step_that_fails_puts_previous_cfg_back(self):
        def failing_step(host, who, arrow, before):
            raise checks.CheckFailed("the Cockpit did not close")

        with unittest.mock.patch.object(checks, "step_cpu_clock", failing_step), \
                self.assertRaises(checks.CheckFailed):
            checks.check_cpu_clock(PI, SESSION)
        self.assertEqual(self.config, REALTIME_CONFIG)


# The digest of the catalog's disc in the software-download tests: 40 lowercase hexadecimal digits.
DISC_DIGEST = "268c6605" + "0" * 32
# The size of that disc in bytes, the shipped Developer CD's: `403111936`.
DISC_SIZE = 403111936
# The identifier of that disc in the catalog.
DISC_IDENTIFIER = "nextstep-3.3-developer"
# The identifier of a smaller disc beside it.
SMALL_DISC_IDENTIFIER = "small-disc"
# The size of the smaller disc in bytes: `1000`.
SMALL_DISC_SIZE = 1000
# The system the stand-in Pi boots.
BOOTED_SYSTEM = "nextstep-3.3"
# The group of every entry of the stand-in catalog.
SOFTWARE_GROUP = "operating-systems"
# What the stand-in Pi's previous.cfg holds.
EMULATOR_CONFIG = b"[System]\nnMachineType = 3\n"


def catalog_entry(identifier, size, kind=checks.DISC_KIND, downloaded=False, address=checks.LOOKUP_ADDRESS):
    """An entry of an answer of checks.SOFTWARE_ROUTE: IDENTIFIER of SIZE bytes and KIND at ADDRESS, shipped, with
    DISC_DIGEST, and DOWNLOADED."""
    return {"identifier": identifier, "name": identifier, "description": "", "group": SOFTWARE_GROUP, "version": "",
            "systems": [BOOTED_SYSTEM], "address": address, "size": size, "algorithm": checks.SHA1_ALGORITHM,
            "digest": DISC_DIGEST, "kind": kind, "cover": "", "origin": "shipped", "downloaded": downloaded}


def lookup_answer(size=DISC_SIZE, digest=DISC_DIGEST, reason=checks.LOOKUP_FOUND):
    """An answer of checks.SOFTWARE_LOOKUP_ROUTE to checks.LOOKUP_ADDRESS with REASON, SIZE and DIGEST."""
    return {"ok": reason == checks.LOOKUP_FOUND, "reason": reason,
            "fields": {"name": "NeXTSTEP 3.3 Developer", "address": checks.LOOKUP_ADDRESS, "kind": checks.DISC_KIND,
                       "algorithm": checks.SHA1_ALGORITHM, "size": size, "digest": digest},
            "page": "https://archive.org/details/NeXTSTEP33CISC"}


class SoftwareHelpersTest(unittest.TestCase):
    """The software-download check's reading of the catalog, the lookup's answer, the download's state and the tree."""

    def test_the_smallest_disc_not_downloaded_is_taken(self):
        entries = [catalog_entry(DISC_IDENTIFIER, DISC_SIZE), catalog_entry(SMALL_DISC_IDENTIFIER, SMALL_DISC_SIZE),
                   catalog_entry("downloaded", 1, downloaded=True), catalog_entry("a-file", 1, kind="file")]
        self.assertEqual(checks.smallest_disc(entries)["identifier"], SMALL_DISC_IDENTIFIER)

    def test_no_disc_left_is_none(self):
        self.assertIsNone(checks.smallest_disc([catalog_entry(DISC_IDENTIFIER, DISC_SIZE, downloaded=True)]))

    def test_a_found_lookup_holds(self):
        self.assertEqual(checks.lookup_problems(lookup_answer(), checks.LOOKUP_ADDRESS), [])

    def test_a_lookup_that_found_nothing_says_its_reason(self):
        self.assertEqual(checks.lookup_problems(lookup_answer(reason="lookup.choose"), checks.LOOKUP_ADDRESS),
                         ["the lookup answered lookup.choose rather than lookup.found"])

    def test_a_lookup_with_a_short_digest_and_no_size_fails(self):
        answer = lookup_answer(size=0, digest="268c")
        self.assertEqual(checks.lookup_problems(answer, checks.LOOKUP_ADDRESS),
                         ["its size is 0", "its digest is 268c"])

    def test_a_lookup_is_held_against_the_catalog_of_its_address(self):
        entries = [catalog_entry(DISC_IDENTIFIER, DISC_SIZE)]
        self.assertEqual(checks.lookup_against_catalog(lookup_answer()["fields"], entries), [])
        self.assertEqual(checks.lookup_against_catalog(lookup_answer(size=1)["fields"], entries),
                         ["its size is 1, the catalog's 403111936"])

    def test_a_lookup_of_an_address_the_catalog_lacks_has_nothing_to_differ(self):
        entries = [catalog_entry(DISC_IDENTIFIER, DISC_SIZE, address="https://archive.org/download/other/other.iso")]
        self.assertEqual(checks.lookup_against_catalog(lookup_answer(size=1)["fields"], entries), [])

    def test_a_download_has_an_outcome_only_once_it_ended(self):
        outcome = {"reason": checks.DOWNLOAD_FINISHED, "name": DISC_IDENTIFIER}
        ended = {"entry": DISC_IDENTIFIER, "done": DISC_SIZE, "of": DISC_SIZE, "running": False, "outcome": outcome}
        self.assertEqual(checks.download_outcome(ended, DISC_IDENTIFIER), outcome)
        self.assertIsNone(checks.download_outcome(dict(ended, running=True, outcome=None), DISC_IDENTIFIER))
        self.assertIsNone(checks.download_outcome(ended, SMALL_DISC_IDENTIFIER))
        self.assertIsNone(checks.download_outcome(None, DISC_IDENTIFIER))

    def test_a_download_is_waited_for_at_the_least_speed_and_the_slack(self):
        self.assertEqual(checks.download_wait_seconds(checks.DOWNLOAD_BYTES_PER_SECOND_LEAST + 1),
                         2 + checks.DOWNLOAD_WAIT_SLACK_SECONDS)

    def test_the_tree_shows_an_image_at_any_depth(self):
        path = checks.disc_image_path(DISC_IDENTIFIER)
        tree = {"entries": [{"path": "/Disks", "entries": []},
                            {"path": "/Discs", "entries": [{"path": path, "kind": "disc", "bytes": DISC_SIZE}]}]}
        self.assertEqual(path, "/Discs/nextstep-3.3-developer.iso")
        self.assertEqual(checks.tree_bytes(tree, path), DISC_SIZE)
        self.assertIsNone(checks.tree_bytes(tree, checks.disc_image_path(SMALL_DISC_IDENTIFIER)))

    def test_the_catalog_compares_without_what_is_downloaded(self):
        before = {"entries": [catalog_entry(DISC_IDENTIFIER, DISC_SIZE)], "removed": []}
        after = {"entries": [catalog_entry(DISC_IDENTIFIER, DISC_SIZE, downloaded=True)], "removed": []}
        self.assertEqual(checks.catalog_difference(checks.catalog_of(before), checks.catalog_of(after)), "")

    def test_the_catalog_names_what_came_went_and_changed(self):
        before = {"entries": [catalog_entry(DISC_IDENTIFIER, DISC_SIZE), catalog_entry("gone", 1)], "removed": []}
        after = {"entries": [catalog_entry(DISC_IDENTIFIER, 1), catalog_entry("new", 1)],
                 "removed": [{"identifier": "gone"}]}
        self.assertEqual(checks.catalog_difference(checks.catalog_of(before), checks.catalog_of(after)),
                         "added new; gone gone; changed nextstep-3.3-developer; removed ['gone'] rather than []")


class StandInSoftwareAdmin:
    """The admin's software routes, its tree and previous.cfg as testloop.request() answers them, for the
    software-download check: a catalog of ENTRIES, a lookup that answers LOOKUP, a download that ends with OUTCOME at
    the first ask after the check started it (STARTED), a tree that shows each image downloaded with TREE_BYTES, or its
    size where that is None, and a removal of an image that answers REMOVAL_STATUS where it is set. REQUESTS notes each
    POST by its route."""

    def __init__(self, entries):
        """A Pi whose catalog lists ENTRIES and that boots BOOTED_SYSTEM."""
        self.entries = entries
        self.lookup = lookup_answer()
        self.outcome = checks.DOWNLOAD_FINISHED
        self.tree_bytes = None
        self.config = EMULATOR_CONFIG
        self.download = None
        self.started = False
        self.removal_status = None
        self.requests = []

    def listing(self):
        """The answer of checks.SOFTWARE_ROUTE."""
        return {"booted": BOOTED_SYSTEM, "groups": [{"identifier": SOFTWARE_GROUP, "name": "Operating Systems"}],
                "systems": [], "entries": self.entries, "removed": [], "download": self.download, "room": None}

    def remove_disc(self, path):
        """The answer of checks.REMOVE_DISC_ROUTE at PATH: the entry whose image the query names is no longer
        downloaded, or a refusal of REMOVAL_STATUS, or of checks.REASON_NO_DISC where no downloaded entry has that
        image."""
        name = urllib.parse.parse_qs(urllib.parse.urlsplit(path).query)[checks.REMOVE_DISC_NAME_KEY][0]
        if self.removal_status is not None:
            raise testloop.Refused("POST", path, self.removal_status, json.dumps({"reason": "test.disc-not-removed"}))
        if not any(entry["downloaded"] and checks.disc_file_name(entry["identifier"]) == name for entry in self.entries):
            raise testloop.Refused("POST", path, 404, json.dumps({"reason": checks.REASON_NO_DISC}))
        self.entries = [dict(entry, downloaded=False) if checks.disc_file_name(entry["identifier"]) == name else entry
                        for entry in self.entries]
        return json.dumps({"ok": True}).encode()

    def answer(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the body PATH answers, raising testloop.Refused where the admin refuses."""
        if method == "POST":
            self.requests.append(path)
        if path == checks.EMULATOR_CONFIG_ROUTE:
            if method == "POST":
                self.config = data
            return self.config
        if path == checks.FILES_ROUTE:
            images = [{"path": checks.disc_image_path(entry["identifier"]), "kind": "disc",
                       "bytes": entry["size"] if self.tree_bytes is None else self.tree_bytes}
                      for entry in self.entries if entry["downloaded"]]
            return json.dumps({"entries": [{"path": "/Discs", "entries": images}]}).encode()
        if path == checks.SOFTWARE_LOOKUP_ROUTE:
            return json.dumps(self.lookup).encode()
        if path.startswith(checks.REMOVE_DISC_ROUTE + "?"):
            return self.remove_disc(path)
        body = json.loads(data) if data else None
        if path == checks.SOFTWARE_DOWNLOAD_ROUTE:
            entry = next(entry for entry in self.entries if entry["identifier"] == body["entry"])
            self.download = {"entry": entry["identifier"], "done": 0, "of": entry["size"], "running": True,
                             "outcome": None}
            self.started = True
            return json.dumps({"reason": checks.DOWNLOAD_STARTED}).encode()
        if path == checks.SOFTWARE_REMOVE_ROUTE:
            self.entries = [entry for entry in self.entries if entry["identifier"] != body["entry"]]
            return json.dumps(dict(self.listing(), ok=True)).encode()
        if path == checks.SOFTWARE_ROUTE and method == "POST":
            added = dict(body["entry"], identifier="added-disc", origin="added", downloaded=False)
            self.entries = self.entries + [added]
            return json.dumps(dict(self.listing(), ok=True)).encode()
        if self.started and self.download["running"]:
            self.download = dict(self.download, done=self.download["of"], running=False,
                                 outcome={"reason": self.outcome})
            if self.outcome == checks.DOWNLOAD_FINISHED:
                identifier = self.download["entry"]
                self.entries = [dict(entry, downloaded=True) if entry["identifier"] == identifier else entry
                                for entry in self.entries]
        return json.dumps(self.listing()).encode()


class SoftwareDownloadCheckTest(unittest.TestCase):
    """The software-download check looks up, downloads, and puts the catalog and previous.cfg back, also where a step
    fails. The admin is played by StandInSoftwareAdmin, and the Workspace, the lease and the notes by stand-ins."""

    def setUp(self):
        self.admin = StandInSoftwareAdmin([catalog_entry(DISC_IDENTIFIER, DISC_SIZE),
                                           catalog_entry(SMALL_DISC_IDENTIFIER, SMALL_DISC_SIZE)])
        self.workspaces = []
        for module, name, value in ((testloop, "request", self.admin.answer),
                                    (checks, "wait_for_workspace", lambda host, who: self.workspaces.append(host)),
                                    (checks, "lease_kept", lambda host, who: contextlib.nullcontext()),
                                    (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def test_the_smallest_disc_downloads_and_everything_is_as_it_was(self):
        text = checks.check_software_download(PI, SESSION)
        self.assertIn("small-disc, 0 MB in 0 s, download.finished, size and digest checked by the admin, "
                      "at /Discs/small-disc.iso with 1000 bytes", text)
        self.assertIn("/Discs/small-disc.iso was removed", text)
        self.assertIn("the catalog is as it was; previous.cfg is as it was", text)
        self.assertIn(checks.REMOVE_DISC_ROUTE + "?name=small-disc.iso", self.admin.requests)
        self.assertEqual(self.workspaces, [PI, PI])

    def test_a_catalog_without_a_disc_downloads_the_looked_up_one_and_takes_it_out(self):
        self.admin.entries = [catalog_entry(DISC_IDENTIFIER, DISC_SIZE, downloaded=True)]
        text = checks.check_software_download(PI, SESSION)
        self.assertIn("added-disc (added)", text)
        self.assertIn("the added entry added-disc was taken out", text)
        self.assertEqual([entry["identifier"] for entry in self.admin.entries], [DISC_IDENTIFIER])

    def test_a_download_that_does_not_finish_fails_and_names_no_image(self):
        self.admin.outcome = "download.wrong-digest"
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("download.wrong-digest", str(raised.exception))
        self.assertNotIn("removed", str(raised.exception))
        self.assertFalse(any(path.startswith(checks.REMOVE_DISC_ROUTE) for path in self.admin.requests))
        self.assertIn("the catalog is as it was", str(raised.exception))

    def test_an_image_of_another_size_in_the_tree_fails_and_names_it(self):
        self.admin.tree_bytes = 1
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("with 1 bytes rather than 1000", str(raised.exception))
        self.assertIn("/Discs/small-disc.iso was removed", str(raised.exception))
        self.assertFalse(any(entry["downloaded"] for entry in self.admin.entries))

    def test_an_image_the_card_will_not_delete_fails_the_check(self):
        self.admin.removal_status = 503
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("/Discs/small-disc.iso could not be removed", str(raised.exception))
        self.assertIn("not everything is as it was", str(raised.exception))

    def test_an_image_already_gone_counts_as_removed_once_the_tree_shows_none(self):
        clause, removed = checks.disc_removed(PI, SMALL_DISC_IDENTIFIER)
        self.assertEqual(clause, "/Discs/small-disc.iso was removed")
        self.assertTrue(removed)

    def test_a_lookup_that_differs_from_the_catalog_downloads_nothing(self):
        self.admin.lookup = lookup_answer(size=1)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("its size is 1", str(raised.exception))
        self.assertNotIn(checks.SOFTWARE_DOWNLOAD_ROUTE, self.admin.requests)

    def test_a_changed_previous_cfg_is_written_back_after_a_failure(self):
        self.admin.lookup = lookup_answer(reason="lookup.unreachable")
        original = testloop.request

        def changing(host, path, *arguments, **options):
            """testloop.request(), with previous.cfg changed by the lookup."""
            if path == checks.SOFTWARE_LOOKUP_ROUTE:
                self.admin.config = b"changed"
            return original(host, path, *arguments, **options)

        with unittest.mock.patch.object(testloop, "request", changing), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("previous.cfg was written back", str(raised.exception))
        self.assertEqual(self.admin.config, EMULATOR_CONFIG)

    def test_a_download_that_runs_already_changes_nothing(self):
        self.admin.download = {"entry": DISC_IDENTIFIER, "done": 0, "of": DISC_SIZE, "running": True, "outcome": None}
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_software_download(PI, SESSION)
        self.assertIn("nothing changed", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_it_runs_with_the_session_only_where_named(self):
        self.assertIs(checks.SESSION_CHECKS["software-download"], checks.check_software_download)
        self.assertNotIn("software-download", checks.DEFAULT_CHECKS)


# The system the system-fetch check fetches in these tests, its archive's and its disk's bytes, and a larger one.
FETCHED_SYSTEM = "nextstep-2.2"
FETCHED_SIZE = 2000000
FETCHED_UNPACKED = 8000000
LARGER_SYSTEM = "nextstep-4.2"
# What previous.cfg holds once the disk route was asked to boot FETCHED_SYSTEM.
BOOTING_CONFIG = b"[System]\nnMachineType = 3\n[HardDisk]\nszImageName = /disks/nextstep-2.2.dd\n"
# The kernel the Pi runs in these tests, which testloop.status() names.
PI_COMMIT = "6a14553f"


def setup_system(identifier, size, here=False):
    """An entry of checks.SETUP_ROUTE's systems for IDENTIFIER, whose archive weighs SIZE bytes and whose disk four times
    that, on the card where HERE is set."""
    return {"identifier": identifier, "name": identifier, "size": size, "unpacked": 4 * size, "here": here,
            "booting": False}


class SystemHelpersTest(unittest.TestCase):
    """The system-fetch check's choice of a system, its reading of the job's record and its deadline."""

    def test_the_smallest_system_not_on_the_card_is_taken(self):
        systems = [setup_system(LARGER_SYSTEM, 3 * FETCHED_SIZE), setup_system(FETCHED_SYSTEM, FETCHED_SIZE),
                   setup_system(BOOTED_SYSTEM, 1, here=True)]
        self.assertEqual(checks.system_to_fetch(systems)["identifier"], FETCHED_SYSTEM)

    def test_every_system_on_the_card_is_none(self):
        self.assertIsNone(checks.system_to_fetch([setup_system(BOOTED_SYSTEM, 1, here=True)]))

    def test_a_fetch_has_an_outcome_only_once_it_ended(self):
        ended = {"do": "fetch", "system": FETCHED_SYSTEM, "finished_at": 1, "ok": True}
        self.assertEqual(checks.fetch_outcome(ended, FETCHED_SYSTEM), ended)
        self.assertIsNone(checks.fetch_outcome(dict(ended, finished_at=None), FETCHED_SYSTEM))
        self.assertIsNone(checks.fetch_outcome(ended, LARGER_SYSTEM))
        self.assertIsNone(checks.fetch_outcome(dict(ended, do="install"), FETCHED_SYSTEM))
        self.assertIsNone(checks.fetch_outcome(None, FETCHED_SYSTEM))

    def test_a_job_runs_until_its_record_ends(self):
        self.assertTrue(checks.job_running({"finished_at": None}))
        self.assertFalse(checks.job_running({"finished_at": 1}))
        self.assertFalse(checks.job_running(None))

    def test_a_fetch_is_waited_for_as_a_download_and_an_unpack_at_the_least_speed(self):
        system = {"size": checks.DOWNLOAD_BYTES_PER_SECOND_LEAST + 1,
                  "unpacked": checks.UNPACK_BYTES_PER_SECOND_LEAST + 1}
        self.assertEqual(checks.fetch_wait_seconds(system), 2 + checks.DOWNLOAD_WAIT_SLACK_SECONDS + 2)


class StandInSetupAdmin:
    """The admin's setup, disk route, previous.cfg and the test build's removal of a system's disk as
    testloop.request() answers them, for the system-fetch check: SYSTEMS, a fetch that ends at the first ask after the
    check asked for it with OK, or with FAILED where OK is false, a NeXT that boots the system previous.cfg names, and a
    removal that answers REMOVAL_STATUS where it is set. The disk route only asks the emulator, so the fetched disk is
    in previous.cfg once take_requests() plays the emulator's tick, and PENDING says it still waits. REQUESTS notes each
    POST by its route."""

    def __init__(self):
        """A Pi that boots BOOTED_SYSTEM and whose card lacks FETCHED_SYSTEM and LARGER_SYSTEM, with room for both."""
        self.systems = [setup_system(BOOTED_SYSTEM, FETCHED_SIZE, here=True),
                        setup_system(LARGER_SYSTEM, 3 * FETCHED_SIZE), setup_system(FETCHED_SYSTEM, FETCHED_SIZE)]
        self.room = 10 * FETCHED_UNPACKED
        self.needs = FETCHED_UNPACKED
        self.capabilities = {"terminal": False, "setup": [checks.FETCH_JOB]}
        self.progress = None
        self.asked = False
        self.ok = True
        self.config = EMULATOR_CONFIG
        self.removal_status = None
        self.asks_to_end = 1
        self.requests = []
        self.pending = False

    def take_requests(self):
        """The emulator's tick: a disk the disk route asked for goes into previous.cfg, and none waits any more."""
        if self.pending:
            self.config = BOOTING_CONFIG
            self.pending = False

    def system(self, identifier):
        """The entry of SYSTEMS for IDENTIFIER."""
        return next(system for system in self.systems if system["identifier"] == identifier)

    def setup(self):
        """The answer of checks.SETUP_ROUTE, which ends the fetch the check asked for at its ASKS_TO_END-th ask after it,
        never where that is None: its disk on the card where OK is set."""
        if self.asked and self.progress["finished_at"] is None and self.asks_to_end is not None:
            self.asks_to_end -= 1
        if self.asked and self.progress["finished_at"] is None and self.asks_to_end == 0:
            self.progress = dict(self.progress, finished_at=2, ok=self.ok,
                                 failed=None if self.ok else {"step": "download", "reason": "setup.download-failed"})
            if self.ok:
                self.systems = [dict(system, here=True) if system["identifier"] == self.progress["system"] else system
                                for system in self.systems]
        booting = FETCHED_SYSTEM if self.config == BOOTING_CONFIG else BOOTED_SYSTEM
        systems = [dict(system, booting=system["identifier"] == booting) for system in self.systems]
        return {"systems": systems, "default": BOOTED_SYSTEM, "emulator": "previous", "needs": self.needs,
                "room": self.room, "progress": self.progress, "capabilities": self.capabilities}

    def remove_system(self, path):
        """The answer of checks.REMOVE_SYSTEM_ROUTE at PATH: the system the query names is no longer on the card, or a
        refusal of REMOVAL_STATUS, of test.system-in-a-drive where the NeXT boots it, or of checks.REASON_NO_SYSTEM
        where the card lacks it."""
        name = urllib.parse.parse_qs(urllib.parse.urlsplit(path).query)[checks.REMOVE_SYSTEM_NAME_KEY][0]
        if self.removal_status is not None:
            raise testloop.Refused("POST", path, self.removal_status,
                                   json.dumps({"reason": "test.system-not-removed"}))
        if name == FETCHED_SYSTEM and self.config == BOOTING_CONFIG:
            raise testloop.Refused("POST", path, 409, json.dumps({"reason": "test.system-in-a-drive"}))
        if not self.system(name)["here"]:
            raise testloop.Refused("POST", path, 404, json.dumps({"reason": checks.REASON_NO_SYSTEM}))
        self.systems = [dict(system, here=False) if system["identifier"] == name else system
                        for system in self.systems]
        return json.dumps({"ok": True}).encode()

    def answer(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the body PATH answers, raising testloop.Refused where the admin refuses."""
        if method == "POST":
            self.requests.append(path)
        if path == checks.EMULATOR_CONFIG_ROUTE:
            if method == "POST":
                self.config = data
            return self.config
        if path.startswith(checks.REMOVE_SYSTEM_ROUTE + "?"):
            return self.remove_system(path)
        if path == checks.BOOT_DISK_ROUTE:
            self.pending = True
            return json.dumps(dict(self.setup(), ok=True, reason=checks.DISK_BOOTING)).encode()
        if path == checks.SETUP_ROUTE and method == "POST":
            body = json.loads(data)
            self.progress = {"do": body["do"], "system": body["system"], "started_at": 1, "finished_at": None,
                             "ok": None, "part": {"done": 0, "of": FETCHED_SIZE}}
            self.asked = True
            return json.dumps({"ok": True, "reason": checks.SETUP_ASKED}).encode()
        return json.dumps(self.setup()).encode()


class FirstStartCheckTest(unittest.TestCase):
    """The first-start check's parts: the dialog it waits for, and the route that names and unnames the system."""

    def test_only_the_first_starts_dialog_counts(self):
        self.assertTrue(checks.first_start_shown({"previous": {"dialog": "first_start"}}))
        self.assertFalse(checks.first_start_shown({"previous": {"dialog": "none"}}))
        self.assertFalse(checks.first_start_shown({}))

    def test_a_system_is_named_with_its_identifier_and_unnamed_without_a_query(self):
        asked = []
        with unittest.mock.patch.object(testloop, "request",
                                        lambda host, path, data=None, method="GET", **rest: asked.append((path, method))):
            checks.first_system_named(PI, "openstep-4.2")
            checks.first_system_named(PI, None)
        self.assertEqual(asked, [("/api/test/first-system?name=openstep-4.2", "POST"), ("/api/test/first-system", "POST")])

    def test_the_welcome_panel_is_waited_for_on_screenshots_for_as_long_as_a_start(self):
        waited = []
        with unittest.mock.patch.object(checks, "lease_kept", lambda host, who: contextlib.nullcontext()), \
                unittest.mock.patch.object(testloop, "wait_for_screen",
                                           lambda host, name, seconds: waited.append((host, name, seconds))):
            checks.wait_for_welcome_panel(PI, SESSION)
        self.assertEqual(waited, [(PI, "welcome_panel", checks.START_WAIT_SECONDS)])
        self.assertIn(checks.WELCOME_PANEL_SCREEN, screens.load_screens())


class FetchedDiskComparedTest(unittest.TestCase):
    """The system-fetch check reads the fetched disk's SHA-1 back a part an ask (checks.SYSTEM_DIGEST_ROUTE) and
    compares it with the local disk of its name in the folder checks.SYSTEM_DISKS_VARIABLE names."""

    # The local test disk's bytes.
    DISK = b"a fetched disk"

    def setUp(self):
        self.folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.folder)
        with open(os.path.join(self.folder, FETCHED_SYSTEM + ".dd"), "wb") as disk:
            disk.write(self.DISK)
        self.asked = []

    def compare(self, answers):
        """checks.fetched_disk_compared() with the folder set and the admin answering ANSWERS in turn; the clause."""
        answers = iter(answers)

        def answer(host, path, repeatable=None, **rest):
            """Stands in for testloop.request(): notes the query and gives the next answer."""
            self.asked.append(urllib.parse.parse_qs(urllib.parse.urlsplit(path).query))
            return json.dumps(next(answers)).encode()

        with unittest.mock.patch.dict(os.environ, {checks.SYSTEM_DISKS_VARIABLE: self.folder}), \
                unittest.mock.patch.object(testloop, "request", answer):
            return checks.fetched_disk_compared(PI, FETCHED_SYSTEM)

    def test_the_disk_is_read_back_over_several_asks_and_matches(self):
        digest = hashlib.sha1(self.DISK).hexdigest()
        text = self.compare([{"read": 8, "of": 14}, {"read": 14, "of": 14, "sha1": digest}])
        self.assertIn("has the SHA-1 of %s, %s" % (os.path.join(self.folder, FETCHED_SYSTEM + ".dd"), digest), text)
        self.assertEqual([asked["from"] for asked in self.asked], [["0"], ["8"]])
        self.assertEqual(self.asked[0]["name"], [FETCHED_SYSTEM])

    def test_a_disk_of_another_sha1_fails_the_check(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.compare([{"read": 14, "of": 14, "sha1": "0" * 40}])
        self.assertIn("has the SHA-1 %s" % ("0" * 40), str(raised.exception))

    def test_without_a_local_disk_nothing_is_asked(self):
        with unittest.mock.patch.dict(os.environ, {checks.SYSTEM_DISKS_VARIABLE: ""}):
            text = checks.fetched_disk_compared(PI, FETCHED_SYSTEM)
        self.assertIn("compared with none", text)
        self.assertEqual(self.asked, [])


class SystemFetchCheckTest(unittest.TestCase):
    """The system-fetch check fetches a system, starts the NeXT from it, and puts previous.cfg and the card back, also
    where a step fails. The admin is played by StandInSetupAdmin, and the Workspace, the NeXT's power, the Pi's restart,
    the lease and the notes by stand-ins."""

    def setUp(self):
        self.admin = StandInSetupAdmin()
        self.steps = []
        for module, name, value in (
                (testloop, "request", self.admin.answer),
                (testloop, "status", lambda host: {"commit": PI_COMMIT}),
                (testloop, "system_state", lambda host: {}),
                (testloop, "restart", lambda host, commit: self.steps.append("restart %s" % commit)),
                (checks, "workspace_shown", lambda state: True),
                (checks, "wait_for_workspace", lambda host, who: self.steps.append("workspace")),
                (checks, "power_off", lambda host, who: self.steps.append("power off")),
                (checks, "start_next", lambda host, who: self.steps.append("start") or 40),
                (checks, "requests_taken", self.take_requests),
                (checks, "extend_lease", lambda host, who: None),
                (checks, "lease_kept", lambda host, who: contextlib.nullcontext()),
                (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def take_requests(self, host, who):
        """Stands in for checks.requests_taken(): notes the wait, and the emulator takes what waits."""
        self.steps.append("taken")
        self.admin.take_requests()

    def test_the_smallest_system_is_fetched_started_and_removed(self):
        with unittest.mock.patch.dict(os.environ, {checks.SYSTEM_DISKS_VARIABLE: ""}):
            text = checks.check_system_fetch(PI, SESSION)
        self.assertIn("nextstep-2.2 fetched and unpacked in 0 s, 2 MB; its disk was compared with none, as "
                      "PRVSLY_SYSTEM_DISKS names no folder with nextstep-2.2.dd; and its Workspace 40 s after the NeXT "
                      "started", text)
        self.assertIn("NeXTSTEP on the fetched disk was shut down", text)
        self.assertIn("previous.cfg was written back and the Pi restarted to its Workspace", text)
        self.assertIn("the disk of nextstep-2.2 was removed; previous.cfg is as it was", text)
        self.assertEqual(self.admin.config, EMULATOR_CONFIG)
        self.assertFalse(self.admin.system(FETCHED_SYSTEM)["here"])
        self.assertEqual(self.steps, ["workspace", "power off", "taken", "start", "taken", "power off",
                                      "restart %s" % PI_COMMIT, "workspace", "workspace"])

    def test_a_disk_the_emulator_takes_late_is_waited_for_before_previous_cfg_is_put_back(self):
        waits = []

        def take_late(host, who):
            """Stands in for checks.requests_taken(): the emulator takes the disk only at the second wait."""
            waits.append(self.admin.pending)
            if len(waits) == 1:
                raise checks.CheckFailed("the emulator did not take the admin's request within 30 s")
            self.admin.take_requests()

        with unittest.mock.patch.object(checks, "requests_taken", take_late), \
                unittest.mock.patch.object(checks, "saved_evidence", lambda host, name: "kept"):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_system_fetch(PI, SESSION)
        self.assertEqual(waits, [True, True])
        self.assertNotIn("start", self.steps)
        self.assertIn("previous.cfg was written back and the Pi restarted to its Workspace", str(raised.exception))
        self.assertIn("previous.cfg is as it was", str(raised.exception))
        self.assertFalse(self.admin.pending)
        self.assertEqual(self.admin.config, EMULATOR_CONFIG)

    def test_a_fetch_that_fails_names_its_failure_and_changes_nothing(self):
        self.admin.ok = False
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("setup.download-failed", str(raised.exception))
        self.assertIn("the disk of nextstep-2.2 was removed; previous.cfg is as it was", str(raised.exception))
        self.assertNotIn(checks.BOOT_DISK_ROUTE, self.admin.requests)
        self.assertNotIn("restart %s" % PI_COMMIT, self.steps)

    def test_a_start_that_fails_keeps_the_state_of_the_fetched_disk_before_the_pi_is_put_back(self):
        kept = []

        def keep(host, name):
            """Stands in for checks.saved_evidence(): notes NAME and the previous.cfg the Pi holds at that moment."""
            kept.append((name, self.admin.config))
            return "kept"

        def fail_to_start(host, who):
            """Stands in for checks.start_next(): the NeXT never shows its Workspace."""
            raise checks.CheckFailed("no Workspace")

        with unittest.mock.patch.object(checks, "saved_evidence", keep), \
                unittest.mock.patch.object(checks, "start_next", fail_to_start):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_system_fetch(PI, SESSION)
            self.assertEqual(kept, [(checks.SYSTEM_FETCH_STEP, BOOTING_CONFIG)])
            self.assertIn("no Workspace; kept; ", str(raised.exception))
            self.assertEqual(self.admin.config, EMULATOR_CONFIG)
            with unittest.mock.patch.object(checks, "recovered", lambda host, who: "back"):
                self.assertEqual(checks.after_failed_start(PI, SESSION, "system-fetch", raised.exception),
                                 "%s; back" % raised.exception)
            self.assertEqual(len(kept), 1)

    def test_a_disk_the_card_will_not_delete_fails_the_check(self):
        self.admin.removal_status = 503
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("the disk of nextstep-2.2 could not be removed", str(raised.exception))
        self.assertIn("not everything is as it was", str(raised.exception))
        self.assertEqual(self.admin.config, EMULATOR_CONFIG)

    def test_a_fetch_past_its_deadline_is_waited_for_before_its_disk_is_removed(self):
        self.admin.asks_to_end = 2
        with unittest.mock.patch.object(checks, "fetch_wait_seconds", lambda system: 0), \
                unittest.mock.patch.object(checks.time, "sleep", lambda seconds: None):
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.check_system_fetch(PI, SESSION)
        self.assertIn("did not end within 0 s", str(raised.exception))
        self.assertIn("the disk of nextstep-2.2 was removed; previous.cfg is as it was", str(raised.exception))
        self.assertFalse(self.admin.system(FETCHED_SYSTEM)["here"])

    def test_a_fetch_that_never_ends_leaves_its_disk_and_fails_the_check(self):
        self.admin.asks_to_end = None
        with unittest.mock.patch.object(checks, "fetch_wait_seconds", lambda system: 0), \
                unittest.mock.patch.object(checks.time, "sleep", lambda seconds: None):
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.check_system_fetch(PI, SESSION)
        self.assertIn("the fetch of nextstep-2.2 did not end, so its disk was not removed", str(raised.exception))
        self.assertNotIn("was removed", str(raised.exception))
        self.assertFalse(any(request.startswith(checks.REMOVE_SYSTEM_ROUTE) for request in self.admin.requests))

    def test_a_job_that_runs_already_changes_nothing(self):
        self.admin.progress = {"do": "fetch", "system": LARGER_SYSTEM, "finished_at": None}
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("nothing changed", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_a_card_with_too_little_room_changes_nothing(self):
        self.admin.room = self.admin.needs - 1
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("nothing changed", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_an_admin_without_the_setup_changes_nothing(self):
        self.admin.capabilities = {"terminal": False, "setup": []}
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("takes no fetch", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_a_card_that_holds_every_system_changes_nothing(self):
        self.admin.systems = [dict(system, here=True) for system in self.admin.systems]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_system_fetch(PI, SESSION)
        self.assertIn("every system's disk is on the card already", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_it_runs_with_the_session_only_where_named(self):
        self.assertIs(checks.SESSION_CHECKS["system-fetch"], checks.check_system_fetch)
        self.assertIn("system-fetch", checks.ALL_CHECKS)
        self.assertNotIn("system-fetch", checks.DEFAULT_CHECKS)


# The disk of BOOTED_SYSTEM and a copy of the owner's in the File Viewer's tree of these tests, with their bytes.
OWNER_DISK = "/Disks/nextstep-3.3.dd"
OWNER_BACKUP = "/Disks/Backups/nextstep-3.3-owner.dd"
# The test disk the held-restore check writes under FETCHED_SYSTEM's name, and the copy a backup of it makes.
TEST_DISK = "/Disks/nextstep-2.2.dd"
TEST_BACKUP_NAME = "nextstep-2.2-1.dd"
TEST_BACKUP = "/Disks/Backups/" + TEST_BACKUP_NAME
# The bytes of a test disk, as interface/admin-test/test_disk.hpp's kTestDiskBytes has them: `16` MiB.
TEST_DISK_BYTES = 16 * 1024 * 1024


def disks_tree(disks):
    """An answer of checks.FILES_ROUTE that shows DISKS, a dict of a path with its bytes, in /Disks and its folder of
    copies, as the File Viewer shows them."""
    backups = [{"path": path, "bytes": size} for path, size in disks.items() if path.startswith("/Disks/Backups/")]
    others = [{"path": path, "bytes": size} for path, size in disks.items() if not path.startswith("/Disks/Backups/")]
    return {"entries": [{"path": "/Disks", "entries": others + [{"path": "/Disks/Backups", "entries": backups}]}]}


class DisksShownTest(unittest.TestCase):
    """The held-restore check's reading of the File Viewer's tree and its comparison of two readings."""

    def test_every_disk_and_copy_is_shown_with_its_bytes(self):
        shown = checks.disks_shown(disks_tree({OWNER_DISK: 10, OWNER_BACKUP: 5}))
        self.assertEqual(shown, {OWNER_DISK: 10, OWNER_BACKUP: 5, "/Disks/Backups": None})

    def test_only_a_new_copy_is_a_backup_since(self):
        before = {OWNER_DISK: 10, OWNER_BACKUP: 5, "/Disks/Backups": None}
        after = dict(before, **{TEST_DISK: TEST_DISK_BYTES, TEST_BACKUP: TEST_DISK_BYTES})
        self.assertEqual(checks.backups_since(before, after), [TEST_BACKUP_NAME])
        self.assertEqual(checks.backups_since(after, after), [])

    def test_a_difference_names_what_came_went_and_changed(self):
        before = {OWNER_DISK: 10, OWNER_BACKUP: 5}
        self.assertEqual(checks.disks_difference(before, dict(before)), "")
        after = {OWNER_DISK: 11, TEST_DISK: 1}
        self.assertEqual(checks.disks_difference(before, after),
                         "came %s; went %s; changed %s" % (TEST_DISK, OWNER_BACKUP, OWNER_DISK))

    def test_a_copy_has_an_outcome_only_once_it_ended(self):
        ended = {"do": checks.RESTORE_JOB, "system": FETCHED_SYSTEM, "finished_at": 2, "ok": True}
        self.assertEqual(checks.copy_outcome(ended, checks.RESTORE_JOB, FETCHED_SYSTEM), ended)
        self.assertIsNone(checks.copy_outcome(dict(ended, finished_at=None), checks.RESTORE_JOB, FETCHED_SYSTEM))
        self.assertIsNone(checks.copy_outcome(ended, checks.BACKUP_JOB, FETCHED_SYSTEM))
        self.assertIsNone(checks.copy_outcome(ended, checks.RESTORE_JOB, LARGER_SYSTEM))
        self.assertIsNone(checks.copy_outcome(None, checks.RESTORE_JOB, FETCHED_SYSTEM))


class StandInCopyAdmin:
    """The admin's setup, copy routes, disk route, tree, log, previous.cfg and the test build's test disk, hold of the
    card and removals as testloop.request() answers them, for the held-restore check. A copy ends at the second ask of
    the setup after it was asked for: a restore during which the disk went into a drive fails with
    checks.REASON_MACHINE_IS_RUNNING and logs checks.PLACE_HELD_LINE, unless PLACES_HELD is set, which plays the fault
    of a restore that puts its copy over the held disk. A removal of the test disk while a backup runs is refused with
    checks.REASON_SYSTEM_NOT_REMOVED and logged as the card logs it, unless OPEN_REMOVED is set, which plays a card
    that removes an open file, or OPEN_UNLOGGED, which plays a refusal the log does not name. HOLDS counts the holds of
    the card, and REQUESTS notes each POST by its route, and MAKE_DISK_WAITS the timeout and answer seconds the test
    disk was asked with."""

    def __init__(self):
        """A Pi that boots BOOTED_SYSTEM, whose card lacks FETCHED_SYSTEM and holds one copy of the owner's."""
        self.systems = [setup_system(BOOTED_SYSTEM, FETCHED_SIZE, here=True), setup_system(FETCHED_SYSTEM, FETCHED_SIZE)]
        self.disks = {OWNER_DISK: 10, OWNER_BACKUP: 5}
        self.config = EMULATOR_CONFIG
        self.progress = None
        self.asks_to_end = None
        self.held = False
        self.places_held = False
        self.open_removed = False
        self.open_unlogged = False
        self.holds = 0
        self.make_disk_waits = None
        self.log = "banner\n"
        self.requests = []

    def here(self, identifier, here):
        """Notes in SYSTEMS whether the disk of IDENTIFIER is on the card."""
        self.systems = [dict(system, here=here) if system["identifier"] == identifier else system
                        for system in self.systems]

    def copy_started(self, job, identifier):
        """Starts the copy JOB of IDENTIFIER, which ends at the second ask of the setup."""
        self.progress = {"do": job, "system": identifier, "started_at": 1, "finished_at": None, "ok": None}
        self.asks_to_end = 2
        self.held = False
        return json.dumps({"ok": True, "reason": checks.SETUP_ASKED}).encode()

    def copy_ended(self):
        """Ends the copy that runs: a backup writes TEST_BACKUP, and a restore fails where its disk went into a drive."""
        refused = self.progress["do"] == checks.RESTORE_JOB and self.held and not self.places_held
        if self.progress["do"] == checks.BACKUP_JOB:
            self.disks[TEST_BACKUP] = TEST_DISK_BYTES
        if refused:
            self.log += checks.PLACE_HELD_LINE + "/disks/nextstep-2.2.dd\n"
        self.progress = dict(self.progress, finished_at=2, ok=not refused,
                             failed={"step": "place", "reason": checks.REASON_MACHINE_IS_RUNNING} if refused else None)

    def setup(self):
        """The answer of checks.SETUP_ROUTE, which ends the copy that runs at its second ask."""
        if self.progress is not None and self.progress["finished_at"] is None:
            self.asks_to_end -= 1
            if self.asks_to_end == 0:
                self.copy_ended()
        return {"systems": self.systems, "default": BOOTED_SYSTEM, "emulator": "previous", "needs": 0, "room": 0,
                "progress": self.progress, "capabilities": {"terminal": False, "setup": []}}

    def removed(self, path, key, files, missing_reason):
        """Removes the file of FILES whose name the query of PATH names under KEY, or refuses with MISSING_REASON."""
        name = urllib.parse.parse_qs(urllib.parse.urlsplit(path).query)[key][0]
        found = [file for file in files if file.endswith("/" + name)]
        if not found:
            raise testloop.Refused("POST", path, 404, json.dumps({"reason": missing_reason}))
        del self.disks[found[0]]
        return json.dumps({"ok": True}).encode()

    def answer(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the body PATH answers, raising testloop.Refused where the admin refuses."""
        if method == "POST":
            self.requests.append(path.split("?")[0])
        if path == checks.EMULATOR_CONFIG_ROUTE:
            if method == "POST":
                self.config = data
            return self.config
        if path == checks.FILES_ROUTE:
            return json.dumps(disks_tree(self.disks)).encode()
        if path.startswith(checks.MAKE_DISK_ROUTE + "?"):
            self.make_disk_waits = (timeout, answer_seconds)
            self.disks[TEST_DISK] = TEST_DISK_BYTES
            self.here(FETCHED_SYSTEM, True)
            return json.dumps({"ok": True}).encode()
        if path.startswith(checks.CARD_HOLD_ROUTE + "?"):
            self.holds += 1
            return json.dumps({"ok": True}).encode()
        if path.startswith(checks.REMOVE_BACKUP_ROUTE + "?"):
            return self.removed(path, checks.REMOVE_BACKUP_NAME_KEY, [file for file in self.disks
                                                                        if file.startswith("/Disks/Backups/")],
                                checks.REASON_NO_BACKUP)
        if path.startswith(checks.REMOVE_SYSTEM_ROUTE + "?"):
            if self.config == BOOTING_CONFIG:
                raise testloop.Refused("POST", path, 409, json.dumps({"reason": "test.system-in-a-drive"}))
            if TEST_DISK not in self.disks:
                raise testloop.Refused("POST", path, 404, json.dumps({"reason": checks.REASON_NO_SYSTEM}))
            backing_up = (self.progress is not None and self.progress["do"] == checks.BACKUP_JOB
                          and self.progress["finished_at"] is None)
            if backing_up and not self.open_removed:
                if not self.open_unlogged:
                    self.log += "card: Not removing SD:/disks/nextstep-2.2.dd: it is open\n"
                raise testloop.Refused("POST", path, 503, json.dumps({"reason": checks.REASON_SYSTEM_NOT_REMOVED}))
            del self.disks[TEST_DISK]
            self.here(FETCHED_SYSTEM, False)
            return json.dumps({"ok": True}).encode()
        if path == checks.BOOT_DISK_ROUTE:
            self.config = BOOTING_CONFIG
            self.held = self.progress is not None and self.progress["finished_at"] is None
            return json.dumps({"ok": True, "reason": checks.DISK_BOOTING}).encode()
        if path == checks.BACKUP_ROUTE:
            return self.copy_started(checks.BACKUP_JOB, json.loads(data)["system"])
        if path == checks.RESTORE_ROUTE:
            body = json.loads(data)
            if body["backup"] != TEST_BACKUP_NAME:
                raise testloop.Refused("POST", path, 404, json.dumps({"reason": "setup.no-such-backup"}))
            return self.copy_started(checks.RESTORE_JOB, body["system"])
        return json.dumps(self.setup()).encode()


class HeldRestoreCheckTest(unittest.TestCase):
    """The held-restore check copies a test disk, has a restore fail whose disk went into a drive, and puts the drive,
    previous.cfg and the card back, also where a step fails. The admin is played by StandInCopyAdmin, and the
    Workspace, the NeXT's power, the Pi's restart, the lease and the notes by stand-ins."""

    def setUp(self):
        self.admin = StandInCopyAdmin()
        self.steps = []
        for module, name, value in (
                (testloop, "request", self.admin.answer),
                (testloop, "status", lambda host: {"commit": PI_COMMIT}),
                (testloop, "system_state", lambda host: {}),
                (testloop, "restart", lambda host, commit: self.steps.append("restart %s" % commit)),
                (testloop, "log_since_start", lambda host: self.admin.log),
                (checks, "workspace_shown", lambda state: False),
                (checks, "wait_for_workspace", lambda host, who: self.steps.append("workspace")),
                (checks, "power_off", lambda host, who: self.steps.append("power off")),
                (checks, "requests_taken", lambda host, who: self.steps.append("taken")),
                (checks, "extend_lease", lambda host, who: None),
                (checks, "lease_kept", lambda host, who: contextlib.nullcontext()),
                (checks, "note", lambda text: None),
                (time, "sleep", lambda seconds: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def assert_put_back(self):
        """previous.cfg and the disks and copies are as the Pi had them before the check."""
        self.assertEqual(self.admin.config, EMULATOR_CONFIG)
        self.assertEqual(self.admin.disks, {OWNER_DISK: 10, OWNER_BACKUP: 5})
        self.assertFalse(next(system for system in self.admin.systems
                              if system["identifier"] == FETCHED_SYSTEM)["here"])

    def test_a_restore_whose_disk_went_into_a_drive_fails_and_the_pi_is_put_back(self):
        text = checks.check_held_restore(PI, SESSION)
        self.assertIn("test disk nextstep-2.2 backed up as %s" % TEST_BACKUP_NAME, text)
        self.assertIn("the removal of the disk during its backup was refused with %s, and the log says "
                      "'card: Not removing SD:/disks/nextstep-2.2.dd: it is open'" % checks.REASON_SYSTEM_NOT_REMOVED,
                      text)
        self.assertIn("ended after 0.0 s with %s" % checks.REASON_MACHINE_IS_RUNNING, text)
        self.assertIn("previous.cfg was written back and the Pi restarted to its Workspace", text)
        self.assertIn("previous.cfg is as it was byte for byte; the disks and copies are as they were", text)
        self.assertEqual(self.admin.holds, 2)
        self.assertEqual(self.admin.make_disk_waits, (checks.MAKE_DISK_SECONDS, checks.MAKE_DISK_SECONDS))
        self.assertEqual(self.admin.requests, [checks.MAKE_DISK_ROUTE, checks.BACKUP_ROUTE, checks.CARD_HOLD_ROUTE,
                                               checks.REMOVE_SYSTEM_ROUTE, checks.RESTORE_ROUTE,
                                               checks.RESTORE_ROUTE, checks.CARD_HOLD_ROUTE, checks.BOOT_DISK_ROUTE,
                                               checks.EMULATOR_CONFIG_ROUTE, checks.REMOVE_BACKUP_ROUTE,
                                               checks.REMOVE_SYSTEM_ROUTE])
        self.assertEqual(self.steps, ["workspace", "taken", "restart %s" % PI_COMMIT, "workspace", "workspace"])
        self.assert_put_back()

    def test_a_disk_removed_while_its_backup_has_it_open_fails_the_check_and_the_pi_is_put_back(self):
        self.admin.open_removed = True
        with unittest.mock.patch.object(checks, "saved_evidence", lambda host, name: "kept"):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_held_restore(PI, SESSION)
        self.assertIn("the disk of nextstep-2.2 was removed while its backup had it open", str(raised.exception))
        self.assertIn("the disks and copies are as they were", str(raised.exception))
        self.assert_put_back()

    def test_a_refused_removal_the_log_does_not_name_fails_the_check(self):
        self.admin.open_unlogged = True
        with unittest.mock.patch.object(checks, "saved_evidence", lambda host, name: "kept"):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_held_restore(PI, SESSION)
        self.assertIn("the removal of nextstep-2.2 was refused, but the log holds no new line", str(raised.exception))
        self.assert_put_back()

    def test_a_restore_that_puts_its_copy_over_the_held_disk_fails_the_check_and_the_pi_is_put_back(self):
        self.admin.places_held = True
        with unittest.mock.patch.object(checks, "saved_evidence", lambda host, name: "kept"):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_held_restore(PI, SESSION)
        self.assertIn("ended with ok True", str(raised.exception))
        self.assertIn("kept", str(raised.exception))
        self.assertIn("the disks and copies are as they were", str(raised.exception))
        self.assert_put_back()

    def test_a_drive_that_takes_the_disk_only_after_the_restore_fails_the_check(self):
        answer = self.admin.answer

        def late(host, path, data=None, method="GET", **keywords):
            """The disk route answers only once the restore that runs has ended."""
            if path == checks.BOOT_DISK_ROUTE:
                while self.admin.progress["finished_at"] is None:
                    self.admin.setup()
            return answer(host, path, data, method, **keywords)

        with unittest.mock.patch.object(testloop, "request", late), \
                unittest.mock.patch.object(checks, "saved_evidence", lambda host, name: "kept"):
            with self.assertRaises(checks.EvidenceKept) as raised:
                checks.check_held_restore(PI, SESSION)
        self.assertIn("the disk went into the drive only once the restore had ended", str(raised.exception))
        self.assert_put_back()

    def test_a_running_job_changes_nothing(self):
        self.admin.progress = {"do": checks.BACKUP_JOB, "system": BOOTED_SYSTEM, "finished_at": None}
        self.admin.asks_to_end = 100
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_held_restore(PI, SESSION)
        self.assertIn("a job runs already", str(raised.exception))
        self.assertEqual(self.admin.requests, [])

    def test_it_runs_with_the_session_only_where_named(self):
        self.assertIs(checks.SESSION_CHECKS["held-restore"], checks.check_held_restore)
        self.assertIn("held-restore", checks.ALL_CHECKS)
        self.assertNotIn("held-restore", checks.DEFAULT_CHECKS)


class AdminPasswordKeysTest(unittest.TestCase):
    """The admin-password check goes from the Cockpit shown alone down to Administration..., opens it and tabs to New
    Password, and types both entries up to Set Password..."""

    def test_from_the_menu_alone_the_keys_go_down_to_administration_open_it_and_tab_to_new_password(self):
        self.assertEqual(checks.keys_to_new_password(),
                         [testloop.USAGE_DOWN] * testloop.downs_to(testloop.ENTRY_ADMINISTRATION)
                         + [testloop.USAGE_RETURN] + [testloop.USAGE_TAB] * testloop.TABS_TO_NEW_PASSWORD)

    def test_both_entries_are_typed_and_tab_goes_on_to_set_password(self):
        self.assertEqual(checks.keys_to_fill_passwords(FIRST_PASSWORD, SECOND_PASSWORD),
                         testloop.typing_usages(FIRST_PASSWORD) + [testloop.USAGE_RETURN]
                         + testloop.typing_usages(SECOND_PASSWORD) + [testloop.USAGE_TAB])

    def test_a_password_no_key_types_alone_is_refused(self):
        with self.assertRaises(testloop.TestLoopError):
            checks.keys_to_fill_passwords(ORIGINAL_PASSWORD, ORIGINAL_PASSWORD)


class TemporaryPasswordTest(unittest.TestCase):
    """The admin-password check draws passwords the admin takes and a key each types, which differ from each other and
    from the Pi's own."""

    def test_each_password_is_as_long_as_allowed_and_typed_by_its_keys(self):
        drawn = checks.temporary_passwords(DRAWN_PASSWORDS, ORIGINAL_PASSWORD)
        self.assertEqual(len(drawn), DRAWN_PASSWORDS)
        for password in drawn:
            with self.subTest(length=len(password)):
                self.assertGreaterEqual(len(password), checks.TEMPORARY_PASSWORD_SHORTEST)
                self.assertLessEqual(len(password), checks.TEMPORARY_PASSWORD_LONGEST)
                self.assertTrue(set(password) <= set(checks.TEMPORARY_PASSWORD_CHARACTERS))
                self.assertEqual(len(testloop.typing_usages(password)), len(password))

    def test_a_draw_of_the_pis_own_password_or_of_one_drawn_before_is_drawn_again(self):
        # Every draw is as short as allowed, and its characters are the next of REPEATED_DRAWS, each a whole password.
        shortest = checks.TEMPORARY_PASSWORD_SHORTEST
        characters = iter(character for draw in REPEATED_DRAWS for character in draw * shortest)
        with unittest.mock.patch.object(checks.secrets, "randbelow", return_value=0), \
                unittest.mock.patch.object(checks.secrets, "choice", lambda alphabet: next(characters)):
            drawn = checks.temporary_passwords(DIFFERENT_DRAWS, "a" * shortest)
        self.assertEqual(drawn, ["b" * shortest, "c" * shortest])

    def test_the_bounds_lie_inside_the_admins(self):
        # kPasswordShortest and kPasswordLongest in interface/admin-access/password.hpp: `8` and `128`.
        self.assertGreaterEqual(checks.TEMPORARY_PASSWORD_SHORTEST, 8)
        self.assertLessEqual(checks.TEMPORARY_PASSWORD_LONGEST, 128)


class AdminPasswordCheckTest(MenuWaits):
    """The admin-password check refuses two entries that differ with an alert, sets a new password through the Cockpit,
    checks the sessions and the passwords over HTTP, and sets the Pi's own password back, also where a step fails. The
    admin's password and sessions are played by stand-ins for testloop's sign_in(), signed_in() and choose_password(),
    and the Cockpit by stand-ins for the keys, the mouse and the screen. Each key changes the picture, except Space where
    ALERT_SHOWS is false and Return after Space where ALERT_CLOSES is false. The menu sets the password typed into New
    Password once Space, Tab and Space answered its question, where CHANGES."""

    # The states the menu goes through: no menu before, then twice shown after F12, closed after the Escapes and shown
    # alone after F12, each time closed after it.
    STATES = [next_state(), next_state(menu=True), next_state(), next_state(menu=True), next_state(),
              next_state(menu=True), next_state(), next_state(menu=True), next_state()]
    # The states that menu_closed() reads after a step that failed with the menu shown: shown, then closed after F12.
    CLOSED_AFTER_FAILURE = [next_state(menu=True), next_state()]
    # The states read up to the failure of a step in the first opening of the menu, and of one in the second.
    FIRST_OPENING = 4
    SECOND_OPENING = 8
    # The keys that answer the question of Set Password... yes, and those that show the alert and close it.
    ANSWERED_YES = [testloop.USAGE_SPACE, testloop.USAGE_TAB, testloop.USAGE_SPACE]
    ALERT_CLOSED = [testloop.USAGE_SPACE, testloop.USAGE_RETURN]

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        self.password = ORIGINAL_PASSWORD
        self.sessions = set()
        self.issued = 0
        self.drawn = 0
        self.changes = True
        self.alert_shows = True
        self.alert_closes = True
        self.mismatch_ends_sessions = False
        self.keeps_sessions = False
        self.sent = self.admin(self.STATES).sent
        for module, name, value in ((testloop, "key", self.press),
                                    (testloop, "mouse", lambda host, dx, dy, buttons: self.sent.append((dx, dy))),
                                    (testloop, "screenshot", lambda host: b"%d" % self.drawn),
                                    (testloop, "admin_password", lambda: ORIGINAL_PASSWORD),
                                    (testloop, "sign_in", self.sign_in),
                                    (testloop, "signed_in", self.signed_in),
                                    (testloop, "choose_password", self.choose_password),
                                    (checks, "temporary_passwords",
                                     lambda count, original: [FIRST_PASSWORD, SECOND_PASSWORD, TEMPORARY_PASSWORD]),
                                    (checks, "PICTURE_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "PASSWORD_WAIT_SECONDS", QUICK_SECONDS),
                                    (tempfile, "tempdir", self.folder)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)
        for kept in (testloop.SESSIONS, testloop.PASSWORDS):
            emptied = unittest.mock.patch.dict(kept, clear=True)
            emptied.start()
            self.addCleanup(emptied.stop)

    def press(self, host, usage):
        """testloop.key() as the Cockpit takes it: the StandInAdmin's SENT gets the key, and the picture changes, except
        for Space where the alert does not show and for Return after Space where the alert does not close."""
        previous = self.sent[-1] if self.sent else None
        self.stand_in_admin.key(host, usage)
        hidden = usage == testloop.USAGE_SPACE and not self.alert_shows
        kept_open = usage == testloop.USAGE_RETURN and previous == testloop.USAGE_SPACE and not self.alert_closes
        if not hidden and not kept_open:
            self.drawn += 1

    def open_session(self):
        """A new session of the stand-in admin, as a Cookie header."""
        self.issued += 1
        cookie = "previously_session=s%d" % self.issued
        self.sessions.add(cookie)
        return cookie

    def sign_in(self, host, password):
        """testloop.sign_in() as the admin answers it: a new session for its PASSWORD, and a refusal otherwise."""
        if password != self.password:
            raise testloop.Refused("POST", testloop.SESSION_ROUTE, 403,
                                   json.dumps({"ok": False, "reason": testloop.REASON_PASSWORD_REFUSED}))
        return self.open_session()

    def signed_in(self, host, cookie):
        """testloop.signed_in() as the admin answers it once the Cockpit's last keys have reached it: the password typed
        into New Password set where those keys answered yes and CHANGES, and every session ended where they closed the
        alert and MISMATCH_ENDS_SESSIONS."""
        if self.changes and self.sent[-len(self.ANSWERED_YES):] == self.ANSWERED_YES and self.password == ORIGINAL_PASSWORD:
            self.change(self.typed())
        if self.mismatch_ends_sessions and self.sent[-len(self.ALERT_CLOSED):] == self.ALERT_CLOSED:
            self.sessions.clear()
        return cookie in self.sessions

    def choose_password(self, host, cookie, password):
        """testloop.choose_password() as the admin answers it: PASSWORD for a session that holds, every session ended
        and a new one handed out."""
        if cookie not in self.sessions:
            raise testloop.Refused("POST", testloop.PASSWORD_ROUTE, 403,
                                   json.dumps({"ok": False, "reason": testloop.REASON_PASSWORD_REQUIRED}))
        self.change(password)
        return self.open_session()

    def change(self, password):
        """Makes PASSWORD the admin's password and ends every session, unless KEEPS_SESSIONS."""
        self.password = password
        if not self.keeps_sessions:
            self.sessions.clear()

    def typed(self):
        """What the keys typed into New Password after the last keys to it (checks.keys_to_new_password()), up to the
        Return that goes on to Repeat Password."""
        prefix = checks.keys_to_new_password()
        start = max(index for index in range(len(self.sent)) if self.sent[index:index + len(prefix)] == prefix)
        characters = checks.TEMPORARY_PASSWORD_CHARACTERS
        by_usage = dict(zip(testloop.typing_usages(characters), characters))
        typed = itertools.takewhile(lambda usage: usage != testloop.USAGE_RETURN, self.sent[start + len(prefix):])
        return "".join(by_usage[usage] for usage in typed)

    def opened(self):
        """What open_menu_with_pointer_home() asks for, in order: the keys, a wait on the state events after each F12,
        and the state read after the one Escape that closes the menu standing alone."""
        waited = events.EVENTS_ROUTE
        return [testloop.USAGE_F12, waited, testloop.USAGE_ESCAPE, testloop.SYSTEM_STATE_ROUTE, testloop.USAGE_F12, waited,
                (-checks.HOME_DISTANCE, -checks.HOME_DISTANCE)]

    def test_a_mismatch_shows_the_alert_a_new_password_is_set_and_the_pis_own_is_set_back(self):
        text = checks.check_admin_password(PI)
        state = testloop.SYSTEM_STATE_ROUTE
        waited = events.EVENTS_ROUTE
        self.assertEqual(self.sent, [state] + self.opened() + checks.keys_to_new_password()
                         + checks.keys_to_fill_passwords(FIRST_PASSWORD, SECOND_PASSWORD) + self.ALERT_CLOSED
                         + [testloop.USAGE_F12, waited] + self.opened() + checks.keys_to_new_password()
                         + checks.keys_to_fill_passwords(TEMPORARY_PASSWORD, TEMPORARY_PASSWORD) + self.ANSWERED_YES
                         + [testloop.USAGE_F12, waited])
        self.assertIn("the alert Passwords Differ, which Return closed", text)
        self.assertIn("ended the session from before", text)
        self.assertTrue(text.endswith("the original password is set back and signs in"), text)
        self.assertEqual((self.password, testloop.PASSWORDS, testloop.SESSIONS), (ORIGINAL_PASSWORD, {}, {}))
        self.assertEqual(os.listdir(self.folder), [])
        for password in (FIRST_PASSWORD, SECOND_PASSWORD, TEMPORARY_PASSWORD):
            self.assertNotIn(password, text)

    def shown_until_failure(self, states_before):
        """Has the menu show after the STATES_BEFORE first states until the F12 after a failure closes it: a new
        StandInAdmin, whose SENT the keys, the mouse and the screen go to for the rest of the test."""
        self.admin(self.STATES[:states_before] + self.CLOSED_AFTER_FAILURE)
        self.sent = self.stand_in_admin.sent

    def failure(self, states_before):
        """The message check_admin_password() fails with where the menu shows after the STATES_BEFORE first states until
        the F12 after the failure closes it (shown_until_failure()), which SENT has to end with. The Pi's own password
        has to be the admin's again in the end, and the check's passwords gone."""
        self.shown_until_failure(states_before)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_admin_password(PI)
        message = str(raised.exception)
        self.assertEqual(self.sent[-2:], [testloop.USAGE_F12, events.EVENTS_ROUTE])
        self.assertIn("; the Cockpit was closed; ", message)
        self.assertEqual((self.password, testloop.PASSWORDS, testloop.SESSIONS), (ORIGINAL_PASSWORD, {}, {}))
        return message

    def test_an_alert_that_does_not_show_fails_and_leaves_the_password_unchanged(self):
        self.alert_shows = False
        message = self.failure(self.FIRST_OPENING)
        self.assertIn("the alert Passwords Differ did not show", message)
        self.assertTrue(message.endswith("the original password was never changed and signs in"), message)
        self.assertEqual(self.sent.count(testloop.USAGE_SPACE), 1)

    def test_a_question_in_place_of_the_alert_that_return_does_not_close_fails(self):
        self.alert_closes = False
        message = self.failure(self.FIRST_OPENING)
        self.assertIn("New Password after Return on the alert did not show", message)
        self.assertTrue(message.endswith("the original password was never changed and signs in"), message)

    def test_a_mismatch_that_ends_the_session_fails(self):
        self.mismatch_ends_sessions = True
        self.assertIn("the session from before the mismatch ended", self.failure(self.FIRST_OPENING))

    def test_a_password_the_menu_did_not_change_fails_and_is_left_as_it_is(self):
        self.changes = False
        message = self.failure(self.SECOND_OPENING)
        self.assertIn("the session from before the new password still holds", message)
        self.assertTrue(message.endswith("the original password was never changed and signs in"), message)

    def test_a_session_from_before_that_still_holds_fails_and_the_pis_own_password_is_set_back(self):
        self.keeps_sessions = True
        message = self.failure(self.SECOND_OPENING)
        self.assertIn("the session from before the new password still holds", message)
        self.assertTrue(message.endswith("the original password is set back and signs in"), message)

    def test_a_password_that_cannot_be_set_back_says_so(self):
        self.keeps_sessions = True
        refusal = testloop.Refused("POST", testloop.PASSWORD_ROUTE, 503, json.dumps({"reason": "password.cannot-be-kept"}))
        self.shown_until_failure(self.SECOND_OPENING)
        with unittest.mock.patch.object(testloop, "choose_password", side_effect=refusal), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_admin_password(PI)
        self.assertIn("the original password could not be set back: %s" % refusal, str(raised.exception))
        self.assertEqual(testloop.PASSWORDS, {})

    def test_an_error_of_the_check_itself_still_closes_the_menu_and_sets_the_pis_own_password_back(self):
        self.shown_until_failure(self.SECOND_OPENING)
        with unittest.mock.patch.object(checks, "require_password_changed", side_effect=KeyError(CHECK_FAULT)), \
                self.assertRaises(KeyError):
            checks.check_admin_password(PI)
        self.assertEqual(self.sent[-2:], [testloop.USAGE_F12, events.EVENTS_ROUTE])
        self.assertEqual((self.password, testloop.PASSWORDS), (ORIGINAL_PASSWORD, {}))

    def test_the_check_presses_nothing_where_the_next_does_not_run_in_nextstep(self):
        for state in (next_state(menu=True), SWITCHED_OFF):
            self.admin([state])
            with self.subTest(state=state), unittest.mock.patch.object(testloop, "key") as pressed:
                with self.assertRaises(checks.CheckFailed):
                    checks.check_admin_password(PI)
                pressed.assert_not_called()
            self.assertEqual(self.password, ORIGINAL_PASSWORD)


# The Cockpit's values MenuKeysTest turns: the Sound panel's Volume, a slider in the settings file, and the Machine
# panel's Swap, a switch in previous.cfg (checks.MENU_VALUES).
VOLUME = next(value for value in checks.MENU_VALUES if value.key == "volume")
SWAP = next(value for value in checks.MENU_VALUES if value.key == "bSwapCmdAlt")
# The settings file and previous.cfg as MenuKeysTest's stand-in Pi holds them before a turn, and the lines a turn
# changes: the volume at its lowest end and one step up, Swap off and on, and the i860's thread, which Previous writes
# as the Pi's cores say at every save of previous.cfg.
SETTINGS_TEXT = b"scale=100\nvolume=0\n"
VOLUME_LOWEST = b"volume=0"
VOLUME_STEPPED = b"volume=10"
CONFIG_TEXT = b"[Dimension]\nbI860Thread = FALSE\n\n[Keyboard]\nbSwapCmdAlt = FALSE\n"
SWAP_OFF = b"bSwapCmdAlt = FALSE"
SWAP_ON = b"bSwapCmdAlt = TRUE"
I860_SINGLE = b"bI860Thread = FALSE"
I860_THREAD = b"bI860Thread = TRUE"
# A line of the settings file the Volume slider does not own, and what a wrong way back makes of it.
SCALE_LINE = b"scale=100"
SCALE_CHANGED = b"scale=90"


class StandInMenuFiles:
    """The settings file and previous.cfg of a Pi as testloop.request() reads and writes them, and the Cockpit's keys
    as checks.turn_value() presses them. FILES holds each file's bytes by its route; a GET gives them, and a POST
    writes them and is noted in POSTED. Each turn is noted in TURNS by its arrow and handed to TURN, which changes
    FILES as the menu's save would, with the number of the turn. Each GET first gives the next of PARTS where a turn
    left some, as a reading while Previous writes the file."""

    def __init__(self, files, turn=None):
        self.files = dict(files)
        self.turn = turn
        self.turns = []
        self.posted = []
        self.parts = []

    def request(self, host, path, data=None, method="GET", timeout=None, repeatable=None):
        """Answers one request for PATH on HOST."""
        if method == "POST":
            self.files[path] = bytes(data)
            self.posted.append(path)
            return b""
        return self.parts.pop(0) if self.parts else self.files[path]

    def turn_value(self, host, value, arrow):
        """Turns VALUE by ARROW, None for a switch."""
        self.turns.append(arrow)
        self.turn(self, value, arrow, len(self.turns))

    def change(self, route, old, new):
        """Replaces OLD by NEW in the file at ROUTE."""
        self.files[route] = self.files[route].replace(old, new)


def slider_turn(files, value, arrow, number):
    """The Volume slider at its lowest end: Up changes nothing, Down steps it up, and Up after that steps it back."""
    if arrow == testloop.USAGE_DOWN:
        files.change(checks.SETTINGS_ROUTE, VOLUME_LOWEST, VOLUME_STEPPED)
    elif VOLUME_STEPPED in files.files[checks.SETTINGS_ROUTE]:
        files.change(checks.SETTINGS_ROUTE, VOLUME_STEPPED, VOLUME_LOWEST)


def switch_turn(files, value, arrow, number):
    """The Swap switch turned over at each turn, with the i860's thread written as the Pi's cores say at each save."""
    text = files.files[checks.EMULATOR_CONFIG_ROUTE]
    files.change(checks.EMULATOR_CONFIG_ROUTE, *((SWAP_OFF, SWAP_ON) if SWAP_OFF in text else (SWAP_ON, SWAP_OFF)))
    files.change(checks.EMULATOR_CONFIG_ROUTE, I860_SINGLE, I860_THREAD)


class MenuKeysTest(unittest.TestCase):
    """The menu-keys check reads its files by section and key, turns each value with the keys and back, and puts both
    files back after it, also where a step failed."""

    def setUp(self):
        for name, value in (("SAVE_WAIT_SECONDS", QUICK_SECONDS), ("SAVE_POLL_SECONDS", QUICK_POLL_SECONDS),
                            ("SAVE_SETTLE_SECONDS", QUICK_POLL_SECONDS)):
            quick = unittest.mock.patch.object(checks, name, value)
            quick.start()
            self.addCleanup(quick.stop)

    def stand_in(self, turn=None):
        """A StandInMenuFiles holding SETTINGS_TEXT and CONFIG_TEXT whose turns TURN makes, which answers
        testloop.request() and checks.turn_value() for the rest of the test."""
        files = StandInMenuFiles({checks.SETTINGS_ROUTE: SETTINGS_TEXT, checks.EMULATOR_CONFIG_ROUTE: CONFIG_TEXT},
                                 turn)
        for module, name, stand_in in ((testloop, "request", files.request), (checks, "turn_value", files.turn_value)):
            patched = unittest.mock.patch.object(module, name, stand_in)
            patched.start()
            self.addCleanup(patched.stop)
        return files

    def test_the_files_are_read_by_section_and_key(self):
        text = b"top = 1\n[Floppy]\nbWriteProtected0 = TRUE\nno value here\n[Keyboard]\nbSwapCmdAlt=FALSE\n" \
               b"bSwapCmdAlt = TRUE\n"
        self.assertEqual(checks.file_values(text), {(None, "top"): "1", ("Floppy", "bWriteProtected0"): "TRUE",
                                                    ("Keyboard", "bSwapCmdAlt"): "TRUE"})
        self.assertEqual(checks.value_name("Floppy", "bWriteProtected0"), "[Floppy] bWriteProtected0")
        self.assertEqual(checks.value_name(None, "volume"), "volume")

    def test_a_shifted_key_is_pressed_with_shift_held(self):
        with unittest.mock.patch.object(testloop, "key") as pressed, \
                unittest.mock.patch.object(testloop, "key_with_shift") as shifted:
            checks.press_keys(PI, [testloop.USAGE_DOWN, checks.SHIFT_TAB, testloop.USAGE_SPACE])
        self.assertEqual([call.args[1] for call in pressed.call_args_list], [testloop.USAGE_DOWN, testloop.USAGE_SPACE])
        self.assertEqual([call.args[1] for call in shifted.call_args_list], [testloop.USAGE_TAB])

    def test_an_entry_opens_with_the_downs_that_light_it_and_return(self):
        self.assertEqual(testloop.keys_to_open(testloop.ENTRY_SOUND),
                         [testloop.USAGE_DOWN] * testloop.downs_to(testloop.ENTRY_SOUND) + [testloop.USAGE_RETURN])

    def test_a_slider_at_its_end_is_stepped_the_other_way_and_back(self):
        files = self.stand_in(slider_turn)
        self.assertEqual(checks.check_value(PI, VOLUME), "Sound: volume 0 to 10 and back")
        self.assertEqual(files.turns, [testloop.USAGE_UP, testloop.USAGE_DOWN, testloop.USAGE_UP])
        self.assertEqual(files.files[checks.SETTINGS_ROUTE], SETTINGS_TEXT)

    def test_a_switch_is_turned_twice_and_what_the_save_also_wrote_is_named(self):
        files = self.stand_in(switch_turn)
        self.assertEqual(checks.check_value(PI, SWAP), "Keyboard & Mouse: [Keyboard] bSwapCmdAlt FALSE to TRUE and back, "
                                                       "the save also wrote [Dimension] bI860Thread")
        self.assertEqual(files.turns, [None, None])

    def test_a_key_the_file_did_not_hold_is_named_unset_with_the_value_it_came_back_to(self):
        # As on next5, whose settings file held no timezone before the check (2026-11-26).
        def turn(files, value, arrow, number):
            files.files[checks.SETTINGS_ROUTE] = SETTINGS_TEXT + (b"timezone=Atlantic/Azores\n" if number == 1
                                                                  else b"timezone=Etc/UTC\n")
        self.stand_in(turn)
        timezone = next(value for value in checks.MENU_VALUES if value.key == "timezone")
        self.assertEqual(checks.check_value(PI, timezone), "Network: timezone unset to Atlantic/Azores and back to Etc/UTC")

    def test_a_pop_up_list_is_opened_and_its_lit_row_chosen_with_return(self):
        timezone = next(value for value in checks.MENU_VALUES if value.key == "timezone")
        with unittest.mock.patch.object(checks, "open_menu_alone"), unittest.mock.patch.object(checks, "close_menu"), \
                unittest.mock.patch.object(checks, "press_keys") as pressed:
            checks.turn_value(PI, timezone, testloop.USAGE_UP)
        self.assertEqual(pressed.call_args.args[1],
                         testloop.keys_to_open(testloop.ENTRY_NETWORK)
                         + [checks.SHIFT_TAB] * checks.SHIFT_TABS_TO_TIME_ZONE
                         + [testloop.USAGE_SPACE, testloop.USAGE_UP, testloop.USAGE_RETURN])

    def test_a_reading_of_part_of_the_file_is_not_taken(self):
        # As on next4, where a reading while Previous wrote previous.cfg held its first lines only.
        def turn(files, value, arrow, number):
            switch_turn(files, value, arrow, number)
            files.parts.append(CONFIG_TEXT[:len(CONFIG_TEXT) // 2])
        self.stand_in(turn)
        self.assertEqual(checks.check_value(PI, SWAP), "Keyboard & Mouse: [Keyboard] bSwapCmdAlt FALSE to TRUE and back, "
                                                       "the save also wrote [Dimension] bI860Thread")

    def test_the_file_is_first_read_once_the_save_is_done(self):
        # As on next4, where a reading 10 ms after the menu closed held previously.cfg open, so the save could not
        # rename it and the file was not saved (2026-11-28).
        events = []

        def request(host, route):
            events.append(route)
            return SETTINGS_TEXT

        with unittest.mock.patch.object(testloop, "request", request), \
                unittest.mock.patch.object(checks.time, "sleep", events.append):
            self.assertEqual(checks.settled_file(PI, checks.SETTINGS_ROUTE, lambda text: True), SETTINGS_TEXT)
        self.assertEqual(events[0], checks.SAVE_SETTLE_SECONDS)

    def test_a_value_the_keys_do_not_change_fails(self):
        self.stand_in(lambda files, value, arrow, number: None)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_value(PI, VOLUME)
        self.assertIn("left volume at 0", str(raised.exception))

    def test_a_way_back_that_changes_another_key_fails(self):
        def turn(files, value, arrow, number):
            slider_turn(files, value, arrow, number)
            if number == 3:
                files.change(checks.SETTINGS_ROUTE, SCALE_LINE, SCALE_CHANGED)
        self.stand_in(turn)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_value(PI, VOLUME)
        self.assertIn("also changed scale", str(raised.exception))

    def test_a_way_back_to_another_value_fails(self):
        def turn(files, value, arrow, number):
            if arrow == testloop.USAGE_DOWN:
                files.change(checks.SETTINGS_ROUTE, VOLUME_LOWEST, VOLUME_STEPPED)
            elif number == 3:
                files.change(checks.SETTINGS_ROUTE, VOLUME_STEPPED, b"volume=20")
        self.stand_in(turn)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_value(PI, VOLUME)
        self.assertIn("from 0 to 10, and the way back to 20", str(raised.exception))

    def test_write_protection_is_seen_in_the_picture_where_the_floppy_drive_is_not_connected(self):
        # As on next5 and next500, whose previous.cfg says bDriveConnected0 = FALSE (2026-11-26).
        floppy = next(value for value in checks.MENU_VALUES if value.kept_with is not None)
        with unittest.mock.patch.object(checks, "check_value", return_value="file") as by_file, \
                unittest.mock.patch.object(checks, "check_switch_shows", return_value="picture") as by_picture:
            self.assertEqual(checks.check_menu_value(PI, floppy, {checks.FLOPPY_CONNECTED: "FALSE"}), "picture")
            self.assertEqual(checks.check_menu_value(PI, floppy, {}), "picture")
            self.assertEqual(checks.check_menu_value(PI, floppy, {checks.FLOPPY_CONNECTED: checks.CONFIG_TRUE}), "file")
            self.assertEqual(checks.check_menu_value(PI, SWAP, {}), "file")
        by_picture.assert_called_with(PI, floppy)
        by_file.assert_called_with(PI, SWAP)

    def switch_in_picture(self, shots):
        """checks.check_switch_shows() on the floppy's MenuValue, with SHOTS as the screenshots in turn and the menu's
        opening, keys and closing stood in. Returns its result and the keys pressed one by one."""
        floppy = next(value for value in checks.MENU_VALUES if value.kept_with is not None)
        with unittest.mock.patch.object(testloop, "screenshot", side_effect=shots), \
                unittest.mock.patch.object(testloop, "key") as pressed, \
                unittest.mock.patch.object(checks, "open_menu_alone"), \
                unittest.mock.patch.object(checks, "press_keys"), \
                unittest.mock.patch.object(checks, "close_menu"):
            result = checks.check_switch_shows(PI, floppy)
        return result, [call.args[1] for call in pressed.call_args_list]

    def test_a_switch_turns_on_and_off_in_the_picture(self):
        result, pressed = self.switch_in_picture([b"off", b"off", b"on", b"off", b"off"])
        self.assertEqual(pressed, [testloop.USAGE_SPACE, testloop.USAGE_SPACE])
        self.assertEqual(result, "Disks: [Floppy] bWriteProtected0 turned on and off in the picture, as "
                                 "[Floppy] bDriveConnected0 is not TRUE")

    def test_a_switch_that_does_not_turn_back_in_the_picture_fails(self):
        with self.assertRaisesRegex(checks.CheckFailed, "did not turn back in the picture"):
            self.switch_in_picture([b"off", b"off", b"on", b"on", b"on"])

    def test_a_file_is_written_back_only_where_it_differs(self):
        files = self.stand_in()
        self.assertEqual(checks.file_put_back(PI, checks.SETTINGS_ROUTE, SETTINGS_TEXT, checks.SETTINGS_NAME),
                         ("previously.cfg is as it was", True))
        files.change(checks.EMULATOR_CONFIG_ROUTE, I860_SINGLE, I860_THREAD)
        self.assertEqual(checks.file_put_back(PI, checks.EMULATOR_CONFIG_ROUTE, CONFIG_TEXT,
                                              checks.EMULATOR_CONFIG_NAME), ("previous.cfg was written back", True))
        self.assertEqual(files.posted, [checks.EMULATOR_CONFIG_ROUTE])
        self.assertEqual(files.files[checks.EMULATOR_CONFIG_ROUTE], CONFIG_TEXT)

    def test_the_files_are_put_back_where_a_step_fails(self):
        files = self.stand_in()
        originals = dict(files.files)

        def failing(host, value, config):
            files.change(checks.EMULATOR_CONFIG_ROUTE, I860_SINGLE, I860_THREAD)
            raise checks.CheckFailed("the Disks panel's keys left the floppy")
        with unittest.mock.patch.object(checks, "require_nextstep_without_menu"), \
                unittest.mock.patch.object(testloop, "status", return_value={}), \
                unittest.mock.patch.object(testloop, "system_state", return_value=next_state()), \
                unittest.mock.patch.object(checks, "menu_closed", return_value=MENU_CLOSED), \
                unittest.mock.patch.object(checks, "check_menu_value", failing), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_menu_keys(PI)
        self.assertEqual(str(raised.exception), "the Disks panel's keys left the floppy; %s; previously.cfg is as it "
                                                "was, previous.cfg was written back" % MENU_CLOSED)
        self.assertEqual(files.files, originals)

    def test_a_fault_of_the_check_puts_the_files_back_and_is_raised_as_it_is(self):
        files = self.stand_in()

        def faulty(host, value, config):
            files.change(checks.SETTINGS_ROUTE, VOLUME_LOWEST, VOLUME_STEPPED)
            raise KeyError(CHECK_FAULT)
        with unittest.mock.patch.object(checks, "require_nextstep_without_menu"), \
                unittest.mock.patch.object(testloop, "status", return_value={}), \
                unittest.mock.patch.object(testloop, "system_state", return_value=next_state()), \
                unittest.mock.patch.object(checks, "menu_closed", return_value=MENU_CLOSED) as closed, \
                unittest.mock.patch.object(checks, "check_menu_value", faulty), \
                self.assertRaises(KeyError):
            checks.check_menu_keys(PI)
        closed.assert_called_once()
        self.assertEqual(files.posted, [checks.SETTINGS_ROUTE])
        self.assertEqual(files.files[checks.SETTINGS_ROUTE], SETTINGS_TEXT)


# The Cockpit's picture in the key window check, and the frames of Startup and of the Machine panel in it, (left, top,
# right, bottom), where the layout puts them: one top edge, the Machine panel the taller.
KEY_WINDOW_PICTURE = (800, 600)
STARTUP_FRAME = (126, 8, 754, 322)
MACHINE_FRAME = (126, 8, 754, 458)
# The frames of Startup and of the Machine panel at the places next4's and next5's settings files held (2026-12-03).
NEXT4_STARTUP_FRAME = (206, 80, 834, 394)
NEXT4_MACHINE_FRAME = (204, 15, 832, 582)
NEXT5_MACHINE_FRAME = (340, 40, 968, 581)
# The pictures check_key_window() takes in turn once each has changed: Startup alone, the Machine panel over it, Startup
# after Escape, the Machine panel alone, Startup over it, the Machine panel in front again, Startup after the close
# button, Startup with the keys in the menu after F10, Startup after F10 back, the Machine panel over Startup after F10,
# Up and Return, and Startup after Escape from it.
KEY_WINDOW_PICTURES = (b"alone", b"over", b"escaped", b"machine", b"behind", b"front", b"closed", b"in_menu", b"back",
                       b"keyed", b"unkeyed")
# Where the stand-in pointer's tip ends after each click of check_key_window(), in turn.
KEY_WINDOW_TIPS = ((60, 70), (60, 50), (440, 390), (745, 18))


class KeyWindowTest(unittest.TestCase):
    """The key window part of the menu-keys check compares the pictures of two panels open at once in the order the
    issue's steps take, and the Escapes close the menu one key window at a time."""

    def setUp(self):
        self.folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.folder, True)
        self.compared = []
        self.clicked = []
        self.pressed = []
        self.differing = None

    def differences(self, first, second, folder, masks=()):
        """checks.differences() of the crops FIRST and SECOND, noted in COMPARED: one pixel at the DIFFERING-th
        comparison, counted from 1, and none at the others."""
        self.compared.append((first, second))
        return (1, (0, 0, 1, 1)) if len(self.compared) == self.differing else (0, None)

    def click_at(self, host, target, folder, slack=checks.POINTER_SLACK):
        """checks.click_at(): notes TARGET and SLACK in CLICKED and gives the next of KEY_WINDOW_TIPS."""
        self.clicked.append((target, slack))
        return KEY_WINDOW_TIPS[len(self.clicked) - 1]

    def run_check(self, frames=(STARTUP_FRAME, MACHINE_FRAME)):
        """checks.check_key_window() with the pictures KEY_WINDOW_PICTURES, the panels' frames FRAMES, and the menu,
        the keys, the mouse and the comparison stood in."""
        pictures = iter(KEY_WINDOW_PICTURES)
        with unittest.mock.patch.object(checks, "open_menu_with_pointer_home"), \
                unittest.mock.patch.object(checks, "steady_picture", return_value=b"menu"), \
                unittest.mock.patch.object(checks, "changed_steady_picture",
                                           lambda host, before, what: next(pictures)), \
                unittest.mock.patch.object(checks, "press_keys", lambda host, keys: self.pressed.append(list(keys))), \
                unittest.mock.patch.object(testloop, "key", lambda host, usage: self.pressed.append(usage)), \
                unittest.mock.patch.object(screens, "picture", return_value=KEY_WINDOW_PICTURE + (b"",)), \
                unittest.mock.patch.object(checks, "panel_frame", side_effect=frames), \
                unittest.mock.patch.object(checks, "click_at", self.click_at), \
                unittest.mock.patch.object(checks, "crop", lambda picture, box: (picture, box)), \
                unittest.mock.patch.object(checks, "differences", self.differences), \
                unittest.mock.patch.object(checks, "escape_until_closed",
                                           lambda host: self.pressed.append("escape until closed")), \
                unittest.mock.patch.object(checks.tempfile, "mkdtemp", return_value=self.folder):
            return checks.check_key_window(PI)

    def test_the_pictures_are_compared_in_the_order_of_the_steps(self):
        text = self.run_check()
        alone, over, escaped, machine, behind, front, closed, _, back, keyed, unkeyed = KEY_WINDOW_PICTURES
        whole = (0, 0) + KEY_WINDOW_PICTURE
        menu = screens.menu_region()
        self.assertEqual(self.compared, [((alone, whole), (escaped, whole)),
                                         ((over, MACHINE_FRAME), (machine, MACHINE_FRAME)), ((over, menu), (machine, menu)),
                                         ((alone, STARTUP_FRAME), (behind, STARTUP_FRAME)), ((alone, menu), (behind, menu)),
                                         ((machine, MACHINE_FRAME), (front, MACHINE_FRAME)), ((machine, menu), (front, menu)),
                                         ((alone, whole), (closed, whole)), ((alone, whole), (back, whole)),
                                         ((over, whole), (keyed, whole)), ((alone, whole), (unkeyed, whole))])
        self.assertEqual(self.pressed, [testloop.keys_to_open(testloop.ENTRY_STARTUP), testloop.USAGE_ESCAPE,
                                        testloop.USAGE_ESCAPE, [testloop.USAGE_UP, testloop.USAGE_RETURN],
                                        testloop.USAGE_F10, testloop.USAGE_F10,
                                        [testloop.USAGE_F10, testloop.USAGE_UP, testloop.USAGE_RETURN],
                                        testloop.USAGE_ESCAPE, "escape until closed"])
        self.assertEqual(self.clicked, [(screens.menu_entry_middle(testloop.ENTRY_MACHINE), checks.POINTER_SLACK),
                                        (screens.menu_entry_middle(testloop.ENTRY_STARTUP), checks.POINTER_SLACK),
                                        (checks.uncovered_middle(MACHINE_FRAME, STARTUP_FRAME), checks.CLICK_SLACK),
                                        (checks.close_button_middle(MACHINE_FRAME), checks.CLICK_SLACK)])
        self.assertIn("Startup and Machine open at once", text)
        self.assertIn("F10, Up and Return opened the Machine panel over Startup with the keyboard alone", text)
        self.assertFalse(os.path.exists(self.folder))

    def test_a_machine_panel_f10_opened_unlike_the_clicked_one_fails_and_keeps_the_pictures(self):
        self.differing = 10
        with self.assertRaisesRegex(checks.CheckFailed, "the Machine panel F10, Up and Return opened over Startup is not"):
            self.run_check()
        self.assertTrue(os.path.isdir(self.folder))

    def test_a_first_click_that_does_more_than_bring_the_panel_to_the_front_fails_and_keeps_the_pictures(self):
        self.differing = 6
        with self.assertRaisesRegex(checks.CheckFailed, "a first click into the Machine panel behind Startup did more"):
            self.run_check()
        self.assertTrue(os.path.isdir(self.folder))

    def test_a_machine_panel_startup_covers_fails(self):
        with self.assertRaisesRegex(checks.CheckFailed, "leaves too little of the Machine panel"):
            self.run_check((MACHINE_FRAME, MACHINE_FRAME))

    def test_the_click_into_the_panel_behind_aims_at_the_largest_part_left_uncovered_below_its_title_bar(self):
        self.assertEqual(checks.uncovered_middle(MACHINE_FRAME, STARTUP_FRAME), (440, 390))
        # next4: Startup leaves strips of 2 pixels at the left, 1 at the right, the part above it below the title bar,
        # and the part below it, the largest.
        self.assertEqual(checks.uncovered_middle(NEXT4_MACHINE_FRAME, NEXT4_STARTUP_FRAME), (518, 488))
        # next5: Startup covers the Machine panel's top left; the part below Startup is larger than the one beside it.
        self.assertEqual(checks.uncovered_middle(NEXT5_MACHINE_FRAME, STARTUP_FRAME), (654, 451))
        # A panel in front that leaves only the title bar uncovered leaves nothing to click into.
        title_bar_bottom = checks.title_bar_bottom(MACHINE_FRAME)
        self.assertIsNone(checks.uncovered_middle(MACHINE_FRAME, (MACHINE_FRAME[0], title_bar_bottom) + MACHINE_FRAME[2:]))
        self.assertEqual(title_bar_bottom, 8 + 1 + 1 + 19 + 2)

    def test_the_close_button_s_middle_is_where_the_kernel_draws_it(self):
        # CloseButtonOf() in interface/nextstep/window.cpp: the bar 2 in from the frame (frame line and ledge), the
        # 15 pixel button 2 in from the bar's right and centered in its 19 pixel bar.
        self.assertEqual(checks.close_button_middle(MACHINE_FRAME), (754 - 2 - 2 - 7, 8 + 2 + 2 + 7))

    def test_an_entry_s_middle_lies_inside_its_row_of_the_layout(self):
        with open(screens.LAYOUT_FILE, encoding="utf-8") as layout_file:
            left, top, width, height = json.load(layout_file)["menu"]["entries"][testloop.ENTRY_MACHINE]
        x, y = screens.menu_entry_middle(testloop.ENTRY_MACHINE)
        self.assertTrue(left < x < left + width and top < y < top + height, (x, y))

    def test_a_kit_measure_is_read_in_pixels_and_an_unknown_one_raises(self):
        self.assertEqual(screens.kit_pixels("window-button"), 15)
        with self.assertRaises(KeyError):
            screens.kit_pixels("no-such-measure")

    def test_a_click_measures_the_pointer_s_scale_on_a_short_way_before_it_aims(self):
        # As on next4, whose pointer a first move aimed with FIRST_POINTER_SCALE took past the compared part of the
        # picture on its way to the Machine panel's close button (2026-12-03).
        aimed = []
        measured = (0.9, 0.8)

        def pointer_to(host, home, target, folder, slack=checks.POINTER_SLACK, first_scale=None):
            aimed.append((target, slack, first_scale))
            return home, target, measured
        target = checks.close_button_middle(NEXT4_MACHINE_FRAME)
        with unittest.mock.patch.object(checks, "move"), unittest.mock.patch.object(checks, "click"), \
                unittest.mock.patch.object(checks, "steady_picture", return_value=b"home"), \
                unittest.mock.patch.object(checks, "pointer_to", pointer_to):
            self.assertEqual(checks.click_at(PI, target, self.folder, checks.CLICK_SLACK), target)
        self.assertEqual(aimed, [((checks.MEASURING_PIXELS, target[1]), checks.POINTER_SLACK, None),
                                 (target, checks.CLICK_SLACK, measured)])

    def test_the_pointer_s_boxes_move_with_the_cut_out_picture(self):
        tip = (40, 30)
        left, top, right, bottom = checks.pointer_box(tip)
        self.assertEqual(checks.pointer_boxes([tip], (10, 20)), [(left - 10, top - 20, right - 10, bottom - 20)])

    def escapes(self, closing):
        """The keys escape_until_closed() presses where the menu shows until the CLOSING-th Escape, its waits cut
        short."""
        keys = []

        def state(host):
            """The structured state: the menu shows until the CLOSING-th Escape."""
            return next_state(menu=len(keys) < closing)
        with unittest.mock.patch.object(checks, "ESCAPE_WAIT_SECONDS", QUICK_SECONDS), \
                unittest.mock.patch.object(checks, "ESCAPE_POLL_SECONDS", QUICK_POLL_SECONDS), \
                unittest.mock.patch.object(testloop, "key", lambda host, usage: keys.append(usage)), \
                unittest.mock.patch.object(testloop, "system_state", state):
            checks.escape_until_closed(PI)
        return keys

    def test_escapes_stop_once_the_menu_no_longer_shows(self):
        self.assertEqual(self.escapes(2), [testloop.USAGE_ESCAPE] * 2)

    def test_a_menu_that_escapes_do_not_close_fails(self):
        with self.assertRaisesRegex(checks.CheckFailed, "still showed after %d Escapes" % checks.ESCAPES_TO_CLOSE_MAX):
            self.escapes(checks.ESCAPES_TO_CLOSE_MAX + 1)


class SchedulerTest(QuickWaits):
    """The scheduler check holds only where the state counts no yield and no sleep from another core."""

    def test_a_kernel_that_counts_none_holds(self):
        self.admin([scheduler_state(0)])
        self.assertEqual(checks.check_scheduler(PI), "no yield, sleep or wait from a core other than 0 since the Pi started")

    def fails(self, log=None, unreadable=False):
        """The message check_scheduler() fails with where the state counts SCHEDULER_CALLS calls and the log since the
        start is LOG, or cannot be read where UNREADABLE."""
        self.admin([scheduler_state(SCHEDULER_CALLS)])
        reading = {"side_effect": testloop.TestLoopError(LOG_UNREADABLE)} if unreadable else {"return_value": log}
        with unittest.mock.patch.object(testloop, "log_since_start", **reading), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_scheduler(PI)
        return str(raised.exception)

    def test_a_call_from_another_core_fails_with_the_count(self):
        message = self.fails(YIELD_LOG)
        self.assertIn("%d yields, sleeps or waits" % SCHEDULER_CALLS, message)

    def test_the_failure_quotes_the_first_line_of_the_log_that_names_a_call(self):
        message = self.fails(YIELD_LOG)
        self.assertIn('"%s"' % FIRST_YIELD_LINE, message)
        self.assertNotIn(SECOND_YIELD_LINE, message)

    def test_a_log_without_such_a_line_or_one_that_cannot_be_read_says_so(self):
        self.assertIn("has no line", self.fails(log_text(NAME_LINE)))
        unreadable = self.fails(unreadable=True)
        self.assertIn("could not be read", unreadable)
        self.assertIn(LOG_UNREADABLE, unreadable)
        self.assertIn("%d yields, sleeps or waits" % SCHEDULER_CALLS, unreadable)

    def test_a_kernel_that_counts_none_reads_no_log(self):
        self.admin([scheduler_state(0)])
        with unittest.mock.patch.object(testloop, "log_since_start") as read:
            checks.check_scheduler(PI)
        read.assert_not_called()

    def test_a_kernel_that_does_not_count_fails(self):
        for state in (next_state(), scheduler_state(None), scheduler_state(True), scheduler_state("0")):
            self.admin([state])
            with self.subTest(state=state), self.assertRaises(checks.CheckFailed) as raised:
                checks.check_scheduler(PI)
            self.assertIn("gives no %s" % checks.SCHEDULER_CALLS_MEMBER, str(raised.exception))


class UsbTest(unittest.TestCase):
    """The usb check names every USB transfer error and every failed hub port request of the log since the start."""

    def usb(self, log):
        """The text check_usb() returns where HOST's log since its start is LOG."""
        with unittest.mock.patch.object(testloop, "log_since_start", return_value=log):
            return checks.check_usb(PI)

    def test_a_start_without_errors_says_so(self):
        self.assertEqual(self.usb(log_text(OTHER_LINE, NAME_LINE)),
                         "no USB transfer error and no failed hub port request since the Pi started")

    def test_a_start_with_errors_counts_and_quotes_each(self):
        text = self.usb(log_text(OTHER_LINE, TRANSFER_ERROR_LINE, HUB_PORT_LINE, NAME_LINE))
        self.assertIn("USB transfer errors since the Pi started: 1, failed hub port requests: 1", text)
        self.assertIn('"%s"' % TRANSFER_ERROR_LINE, text)
        self.assertIn('"%s"' % HUB_PORT_LINE, text)
        self.assertNotIn(NAME_LINE, text)

    def test_every_request_the_hub_could_not_make_on_a_port_counts(self):
        lines = (HUB_PORT_LINE, "Nov 11 08:00:04.00 usbdev1: Cannot get port status (port 1)",
                 "Nov 11 08:00:05.00 usbdev1: Cannot clear C_PORT_ENABLE (port 3)",
                 "Nov 11 08:00:06.00 usbdev1: Cannot clear C_PORT_RESET (port 4)")
        self.assertIn("USB transfer errors since the Pi started: 0, failed hub port requests: %d" % len(lines),
                      self.usb(log_text(*lines)))

    def test_a_log_that_cannot_be_read_fails(self):
        with unittest.mock.patch.object(testloop, "log_since_start",
                                        side_effect=testloop.TestLoopError(LOG_UNREADABLE)), \
                self.assertRaises(testloop.TestLoopError):
            checks.check_usb(PI)

    def test_the_check_runs_only_where_it_is_named_and_after_the_network_check(self):
        self.assertNotIn("usb", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["usb", "network"]), ["network", "usb"])
        self.assertIs(checks.CHECKS["usb"], checks.check_usb)


class StateStreamTest(QuickWaits):
    """The waits on the stream of state events open it again where it cannot be opened, fail with the stream's own
    reason, and wait for the Workspace only on a NeXT that runs."""

    def test_a_running_next_with_its_workspace_ends_the_wait_for_it(self):
        stream = self.stream([([next_state(running=False, screen=testloop.WORKSPACE_SCREEN), POWER_PANEL, WORKSPACE],
                                STREAM_HOLDS)])
        returned = checks.wait_on_state_stream(PI, SESSION, checks.workspace_shown, QUICK_SECONDS, "no Workspace")
        self.assertIs(returned, WORKSPACE)
        self.assertEqual(stream.opened, 1)

    def test_a_workspace_without_a_running_next_does_not_end_the_wait_for_it(self):
        self.stream([([next_state(running=False, screen=testloop.WORKSPACE_SCREEN)], STREAM_HOLDS)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn("did not run with its Workspace shown within", str(raised.exception))

    def test_a_kernel_that_does_not_say_what_nextstep_shows_fails_at_once(self):
        stream = self.stream([([next_state(screen=None), WORKSPACE], STREAM_HOLDS)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn("gives no %s" % testloop.SCREEN_MEMBER, str(raised.exception))
        self.assertEqual(stream.opened, 1)

    def test_a_stream_that_cannot_be_opened_at_first_is_opened_again(self):
        unanswered = testloop.NoAnswer(STREAM_UNANSWERED)
        stream = self.stream([unanswered, unanswered, ([WORKSPACE], STREAM_HOLDS)])
        checks.wait_for_workspace(PI, SESSION)
        self.assertEqual(stream.opened, 3)

    def test_a_stream_that_never_opens_fails_at_the_deadline_with_its_reason(self):
        stream = self.stream([testloop.NoAnswer(STREAM_UNANSWERED)])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn(STREAM_UNANSWERED, str(raised.exception))
        self.assertGreater(stream.opened, 1)

    def test_a_stream_that_ends_fails_with_its_reason(self):
        self.stream([([next_state()], STREAM_ENDS)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn("ended before", str(raised.exception))

    def test_a_deadline_that_passes_fails_with_the_streams_reason(self):
        self.stream([([next_state()], STREAM_HOLDS)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn("did not run with its Workspace shown within", str(raised.exception))
        self.assertIn("reached no such state", str(raised.exception))

    def test_a_stream_the_admin_refuses_fails_with_its_answer_and_is_not_opened_again(self):
        stream = self.stream([testloop.Refused("GET", events.EVENTS_ROUTE, STREAM_REFUSED_STATUS, STREAM_REFUSED_BODY)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn(STREAM_REFUSED_BODY, str(raised.exception))
        self.assertEqual(stream.opened, 1)

    def test_a_stream_the_admin_has_no_room_for_at_first_is_opened_again(self):
        full = testloop.Refused("GET", events.EVENTS_ROUTE, STREAM_FULL_STATUS, STREAM_FULL_BODY)
        stream = self.stream([full, full, ([WORKSPACE], STREAM_HOLDS)])
        checks.wait_for_workspace(PI, SESSION)
        self.assertEqual(stream.opened, 3)

    def test_a_stream_the_admin_never_has_room_for_fails_at_the_deadline_with_its_refusal(self):
        stream = self.stream([testloop.Refused("GET", events.EVENTS_ROUTE, STREAM_FULL_STATUS, STREAM_FULL_BODY)])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn(STREAM_FULL_BODY, str(raised.exception))
        self.assertGreater(stream.opened, 1)

    def test_a_lease_that_is_gone_passes_through(self):
        stream = self.stream([testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease is gone")])
        with self.assertRaises(testloop.NoLease):
            checks.wait_for_workspace(PI, SESSION)
        self.assertEqual(stream.opened, 1)

    def test_a_lease_that_cannot_be_extended_ends_the_wait_before_the_stream_opens(self):
        stream = self.stream([([WORKSPACE], STREAM_HOLDS)])
        refusal = testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease is gone")
        with unittest.mock.patch.object(checks, "extend_lease", side_effect=refusal), \
                self.assertRaises(testloop.NoLease):
            checks.wait_for_workspace(PI, SESSION)
        self.assertEqual(stream.opened, 0)


class QuietTest(QuickWaits):
    """A start waits until NeXTSTEP has run at full speed for QUIET_SECONDS, by the machine's own clock in the speed
    readings, whatever it did before; a busy stretch inside the window, below or above full speed, keeps it waiting.
    The window is measured by the readings' clock, so the readings follow each other without a pause."""

    def setUp(self):
        super().setUp()
        for name, value in (("QUIET_POLL_SECONDS", 0), ("QUIET_WAIT_SECONDS", LATE_SECONDS)):
            patched = unittest.mock.patch.object(checks, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def states(self, shares):
        """Readings of the structured state one second apart by the machine's clock, the NeXT running each second at
        the next of SHARES, in percent of its clock, as a list."""
        cycles, readings = 0, [speed_state(0, 0)]
        for second, share in enumerate(shares, 1):
            cycles += MEGAHERTZ * checks.MICROSECONDS_PER_SECOND * share // checks.PERCENT
            readings.append(speed_state(second * checks.MICROSECONDS_PER_SECOND, cycles))
        return readings

    def test_a_nextstep_at_full_speed_is_quiet_once_the_window_is_full(self):
        admin = self.admin(self.states([checks.PERCENT] * (checks.QUIET_SECONDS + 5)))
        checks.wait_for_quiet(PI)
        self.assertEqual(admin.count(testloop.SYSTEM_STATE_ROUTE), checks.QUIET_SECONDS + 1)

    def test_a_busy_stretch_in_the_window_keeps_it_waiting_until_the_window_is_past_it(self):
        # Quiet for 10 s, as after the Workspace, busy at 60% for 10 s, and at full speed from 20 s on: the first
        # window wholly past the busy stretch is the one from 20 s to 40 s.
        shares = [checks.PERCENT] * 10 + [60] * 10 + [checks.PERCENT] * (checks.QUIET_SECONDS + 5)
        admin = self.admin(self.states(shares))
        checks.wait_for_quiet(PI)
        self.assertEqual(admin.count(testloop.SYSTEM_STATE_ROUTE), 20 + checks.QUIET_SECONDS + 1)

    def test_a_slow_stretch_and_the_catching_up_after_it_keep_it_waiting_though_they_add_up_to_full_speed(self):
        # The emulator makes up for time it lost, so 80% for 5 s and 120% for 5 s come to full speed over any window
        # that holds both, as next5 showed: only the seconds after the catching up are quiet.
        shares = [checks.PERCENT] * 5 + [80] * 5 + [120] * 5 + [checks.PERCENT] * (checks.QUIET_SECONDS + 5)
        admin = self.admin(self.states(shares))
        checks.wait_for_quiet(PI)
        self.assertEqual(admin.count(testloop.SYSTEM_STATE_ROUTE), 15 + checks.QUIET_SECONDS + 1)

    def test_catching_up_above_full_speed_is_busy_as_well(self):
        admin = self.admin(self.states([137] * 5 + [checks.PERCENT] * (checks.QUIET_SECONDS + 5)))
        checks.wait_for_quiet(PI)
        self.assertEqual(admin.count(testloop.SYSTEM_STATE_ROUTE), 5 + checks.QUIET_SECONDS + 1)

    def test_a_nextstep_that_never_runs_at_full_speed_fails_at_the_deadline_with_its_speed(self):
        self.admin(self.states([60] * 10000))
        started = time.monotonic()
        with unittest.mock.patch.object(checks, "QUIET_POLL_SECONDS", QUICK_POLL_SECONDS), \
                unittest.mock.patch.object(checks, "QUIET_WAIT_SECONDS", QUICK_SECONDS), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_quiet(PI)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not run at full speed", str(raised.exception))
        self.assertIn("its last second ran at 60%", str(raised.exception))


class SwitchOnTest(QuickWaits):
    """The NeXT is switched on with restart_next once a state event says it is off, and has to run before the
    Workspace is waited for. Each wait is one on the stream of state events, and the structured state is not asked."""

    def setUp(self):
        super().setUp()
        self.admin([next_state()])

    def test_the_request_is_sent_once_and_a_running_next_goes_on_to_the_workspace(self):
        self.stream([([SWITCHED_OFF], STREAM_HOLDS), ([next_state()], STREAM_HOLDS),
                     ([next_state(), WORKSPACE], STREAM_HOLDS)])
        checks.switch_on(PI, SESSION)
        self.assertEqual(self.stand_in_admin.sent, [events.EVENTS_ROUTE, checks.RESTART_NEXT_ROUTE, events.EVENTS_ROUTE,
                                                    events.EVENTS_ROUTE])

    def test_the_request_is_a_post_with_an_empty_body(self):
        # The admin answers a body of `{}` with 400 request.unreadable and takes only an empty one, as measured on
        # next4.
        self.stream([([SWITCHED_OFF], STREAM_HOLDS), ([WORKSPACE], STREAM_HOLDS)])
        checks.switch_on(PI, SESSION)
        self.assertEqual(self.stand_in_admin.requests, [(checks.RESTART_NEXT_ROUTE, b"", "POST")])

    def test_a_next_that_stays_switched_off_fails_within_the_deadline(self):
        self.stream([([SWITCHED_OFF], STREAM_HOLDS)])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.switch_on(PI, SESSION)
        self.assertLess(time.monotonic() - started, 2 * QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not run", str(raised.exception))
        self.assertEqual(self.stand_in_admin.sent, [events.EVENTS_ROUTE, checks.RESTART_NEXT_ROUTE, events.EVENTS_ROUTE])

    def test_a_request_previous_does_not_take_fails(self):
        self.admin([next_state()], {testloop.ACCEPTED_MEMBER: False, testloop.REASON_MEMBER: "previous_busy"})
        self.stream([([SWITCHED_OFF], STREAM_HOLDS)])
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.switch_on(PI, SESSION)
        self.assertIn("previous_busy", str(raised.exception))
        self.assertEqual(self.stand_in_admin.sent, [events.EVENTS_ROUTE, checks.RESTART_NEXT_ROUTE])

    def test_a_next_that_does_not_show_it_is_off_is_not_asked(self):
        self.stream([([next_state()], STREAM_HOLDS)])
        with self.assertRaises(checks.CheckFailed):
            checks.switch_on(PI, SESSION)
        self.assertEqual(self.stand_in_admin.count(checks.RESTART_NEXT_ROUTE), 0)


class PowerOffTest(QuickWaits):
    """NeXTSTEP is shut down from its Power panel with the power key once and Return. The structured state before the
    power key, the keys and the stream of state events after them are played by stand-ins, and any other request to
    the Pi fails the test (StandInAdmin). The admin's SENT lists the state's route, the keys' usages and the stream's
    route in the order they were asked."""

    def stand_ins(self, before, openings):
        """Has the structured state say BEFORE, the stream of state events open as OPENINGS (StandInStream), and the
        keys go to the StandInAdmin, and returns its SENT."""
        admin = self.admin([before])
        self.stream(openings)
        patched = unittest.mock.patch.object(testloop, "key", admin.key)
        patched.start()
        self.addCleanup(patched.stop)
        return admin.sent

    def failure(self):
        """The message power_off() fails with, which it reaches within the deadline, with the stand-ins that
        stand_ins() set."""
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.power_off(PI, SESSION)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        return str(raised.exception)

    def test_the_panel_from_an_event_is_confirmed_and_the_wait_ends_once_the_next_no_longer_runs(self):
        sent = self.stand_ins(WORKSPACE, [([WORKSPACE, next_state(), POWER_PANEL], STREAM_HOLDS),
                                          ([POWER_PANEL, next_state(), SWITCHED_OFF], STREAM_HOLDS)])
        panel, off = checks.power_off(PI, SESSION)
        self.assertEqual(sent, [testloop.SYSTEM_STATE_ROUTE, testloop.USAGE_F10, events.EVENTS_ROUTE,
                                testloop.USAGE_RETURN, events.EVENTS_ROUTE])
        self.assertGreaterEqual(panel, 0)
        self.assertGreaterEqual(off, 0)

    def test_a_next_that_switches_itself_off_without_the_panel_gets_no_return(self):
        sent = self.stand_ins(WORKSPACE, [([WORKSPACE, SWITCHED_OFF], STREAM_HOLDS)])
        self.assertIn("switched itself off without its Power panel", self.failure())
        self.assertEqual(sent, [testloop.SYSTEM_STATE_ROUTE, testloop.USAGE_F10, events.EVENTS_ROUTE])

    def test_no_key_is_pressed_without_a_running_next_and_its_workspace(self):
        for before in (next_state(), POWER_PANEL, next_state(running=False, screen=testloop.WORKSPACE_SCREEN)):
            with self.subTest(before=before):
                sent = self.stand_ins(before, [([POWER_PANEL], STREAM_HOLDS)])
                self.assertEqual(self.failure(), "the Workspace is not on the screen")
                self.assertEqual(sent, [testloop.SYSTEM_STATE_ROUTE])

    def test_a_kernel_that_does_not_say_what_nextstep_shows_gets_no_key(self):
        sent = self.stand_ins(next_state(screen=None), [([POWER_PANEL], STREAM_HOLDS)])
        self.assertIn("gives no %s" % testloop.SCREEN_MEMBER, self.failure())
        self.assertEqual(sent, [testloop.SYSTEM_STATE_ROUTE])

    def test_no_panel_fails_at_the_deadline_with_the_power_key_pressed_once(self):
        sent = self.stand_ins(WORKSPACE, [([WORKSPACE, next_state()], STREAM_HOLDS)])
        message = self.failure()
        self.assertIn("no Power panel after the power key within", message)
        self.assertIn("reached no such state", message)
        self.assertEqual(sent, [testloop.SYSTEM_STATE_ROUTE, testloop.USAGE_F10, events.EVENTS_ROUTE])

    def test_a_stream_that_ends_before_the_panel_fails_with_the_power_key_pressed_once(self):
        sent = self.stand_ins(WORKSPACE, [([WORKSPACE], STREAM_ENDS)])
        self.assertIn("ended before", self.failure())
        self.assertEqual([item for item in sent if isinstance(item, int)], [testloop.USAGE_F10])

    def test_a_next_that_still_runs_after_return_fails_at_the_deadline(self):
        self.stand_ins(WORKSPACE, [([POWER_PANEL], STREAM_HOLDS), ([POWER_PANEL, next_state()], STREAM_HOLDS)])
        self.assertIn("did not switch itself off after Return within", self.failure())


# The boots a stand-in Pi of PowerOffCheckTest names in its status: before the poweroff request, and after its power
# was restored.
BOOT_BEFORE_POWER_OFF = "boot-before"
BOOT_AFTER_POWER_OFF = "boot-after"
# The answer the admin gives the poweroff request once NeXTSTEP has gone (EmulatorRoutes::AnswerJob() in
# interface/admin-emulator/emulator_routes.cpp).
POWER_OFF_ANSWER = {checks.OK_MEMBER: True, checks.REASON_MEMBER: checks.POWER_OFF_REASON,
                    checks.ACTION_MEMBER: checks.POWER_OFF_ACTION, checks.RUNNING_MEMBER: False}
# The status answers a stand-in Pi gives after the poweroff answer before it goes silent: `2`.
ANSWERS_BEFORE_SILENCE = 2
# The silent asks after which a stand-in Pi that restarts rather than switches off answers again: `3`.
SILENT_ASKS_BEFORE_RESTART = 3
# What PowerOffCheckTest's stand-ins note among the steps: the wait for the Workspace and a read of the log.
WORKSPACE_WAIT = "workspace"
LOG_READ_STEP = "log"
# The server's lines as it acts on a power request (interface/admin-frame/server.hpp).
POWER_CAUSES = checks.reboot_response.server_lines()


def logged(source, text):
    """A line of Circle's log by SOURCE, as CLogger::WriteV() writes it with a timer."""
    return "00:00:41.20 %s: %s" % (source, text)


# Lines of the Pi's log around a poweroff request: a start, the admin's line for the request, the server's line that
# the client took the answer and closed its end, the kernel's line before it switches the Pi off, and its line before
# a restart.
POWER_START = logged("logger", "Circle 50.0.1 started on Raspberry Pi 4 Model B 4GB")
POWER_REQUEST = logged("admin", "192.0.2.1 POST %s 200 board.on-its-way" % checks.POWER_OFF_ROUTE)
POWER_CLOSED = logged("admin", POWER_CAUSES[checks.reboot_response.CLOSED_CONSTANT])
POWERING_OFF = logged("prvsly", checks.POWERING_OFF_MESSAGE)
REBOOTING = logged("prvsly", checks.reboot_response.RESET_MESSAGE)
# The log of a poweroff whose answer the client took before the Pi switched off.
POWER_OFF_IN_ORDER = [POWER_START, POWER_REQUEST, POWER_CLOSED, POWERING_OFF, POWER_START]


class StandInPowerPi:
    """A Pi as the poweroff check meets it: the structured state says its Workspace shows, its status names
    BOOT_BEFORE_POWER_OFF, and the poweroff request gets ANSWER. Its status then answers ANSWERS_BEFORE_SILENCE times
    and goes silent. A Pi that RESTARTS answers again with BOOT_AFTER_POWER_OFF after SILENT_ASKS_BEFORE_RESTART
    silent asks; any other answers with RESTORED_BOOT only once the check asked for its power to be restored by hand
    (checks.note() with POWER_RESTORE_REQUEST_FORMAT), and stays silent for RESTORED_BOOT None. Its log is LOG's lines.
    STEPS lists the routes asked, the reads of the log and the wait for the Workspace in order, RESTORE_ASKED whether
    the hand step was asked for, and ANSWER_SECONDS how long the poweroff request was given for its answer, None before
    it."""

    def __init__(self, answer=None, restarts=False, restored_boot=BOOT_AFTER_POWER_OFF, log=None, state=None):
        self.answer = POWER_OFF_ANSWER if answer is None else answer
        self.restarts = restarts
        self.restored_boot = restored_boot
        self.log = POWER_OFF_IN_ORDER if log is None else log
        self.state = WORKSPACE if state is None else state
        self.steps = []
        self.restore_asked = False
        self.status_asks = 0
        self.silent_asks = 0
        self.answer_seconds = None

    def request(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the structured state, the status and the poweroff answer."""
        self.steps.append(path)
        if path == testloop.SYSTEM_STATE_ROUTE:
            return json.dumps(self.state).encode("utf-8")
        if path == testloop.STATUS_ROUTE:
            return json.dumps({checks.BOOT_MEMBER: BOOT_BEFORE_POWER_OFF}).encode("utf-8")
        if path == checks.POWER_OFF_ROUTE:
            self.answer_seconds = answer_seconds
            return json.dumps(self.answer).encode("utf-8")
        raise AssertionError("an unexpected request for %s" % path)

    def status_once(self, host):
        """testloop.status_once(): the old boot ANSWERS_BEFORE_SILENCE times, then None until the Pi comes back."""
        self.status_asks += 1
        if self.status_asks <= ANSWERS_BEFORE_SILENCE:
            return {checks.BOOT_MEMBER: BOOT_BEFORE_POWER_OFF}
        self.silent_asks += 1
        if self.restarts and self.silent_asks > SILENT_ASKS_BEFORE_RESTART:
            return {checks.BOOT_MEMBER: BOOT_AFTER_POWER_OFF}
        if self.restore_asked and self.restored_boot is not None:
            return {checks.BOOT_MEMBER: self.restored_boot}
        return None

    def note(self, text):
        """checks.note(): marks the hand step as asked where TEXT asks for it."""
        if text == checks.POWER_RESTORE_REQUEST_FORMAT % PI:
            self.restore_asked = True

    def read_log(self, host):
        """testloop.read_log(): the lines of LOG."""
        self.steps.append(LOG_READ_STEP)
        return "\n".join(self.log) + "\n"

    def wait_for_workspace(self, host, who):
        """checks.wait_for_workspace(): noted among the steps."""
        self.steps.append(WORKSPACE_WAIT)


class PowerOffCheckTest(QuickWaits):
    """The poweroff check against a StandInPowerPi, with its waits shortened to QUICK_SECONDS."""

    def setUp(self):
        super().setUp()
        for name in ("POWER_OFF_SILENCE_WAIT_SECONDS", "POWER_OFF_SILENT_SECONDS", "POWER_RESTORE_WAIT_SECONDS"):
            quick = unittest.mock.patch.object(checks, name, QUICK_SECONDS)
            quick.start()
            self.addCleanup(quick.stop)

    def run_check(self, pi):
        """check_poweroff() on PI, a StandInPowerPi, for SESSION; returns its line."""
        with contextlib.ExitStack() as stack:
            for module, name in ((testloop, "request"), (testloop, "status_once"), (testloop, "read_log"),
                                 (checks, "note"), (checks, "wait_for_workspace")):
                stack.enter_context(unittest.mock.patch.object(module, name, getattr(pi, name)))
            stack.enter_context(unittest.mock.patch.object(testloop, "system_state",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.SYSTEM_STATE_ROUTE))))
            stack.enter_context(unittest.mock.patch.object(testloop, "status",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.STATUS_ROUTE))))
            return checks.check_poweroff(PI, SESSION)

    def failure(self, pi):
        """The message check_poweroff() fails with on PI."""
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check(pi)
        return str(raised.exception)

    def test_a_pi_that_switches_off_and_is_switched_on_by_hand_holds(self):
        pi = StandInPowerPi()
        line = self.run_check(pi)
        self.assertIn("power restored by hand", line)
        self.assertTrue(pi.restore_asked)
        self.assertEqual(pi.steps, [testloop.SYSTEM_STATE_ROUTE, testloop.STATUS_ROUTE, checks.POWER_OFF_ROUTE,
                                    LOG_READ_STEP, WORKSPACE_WAIT])

    def test_the_answer_may_take_the_kiosks_wait_for_a_young_next_and_the_shutdown(self):
        pi = StandInPowerPi()
        self.run_check(pi)
        booted_after = checks.header_number(checks.KIOSK_HEADER, checks.BOOTED_AFTER_NAME)
        shutdown = checks.header_number(checks.NEXT_SHUTDOWN_HEADER, checks.SHUTDOWN_WAIT_NAME)
        self.assertGreater(pi.answer_seconds, booted_after + shutdown)

    def test_no_request_is_sent_without_the_workspace(self):
        pi = StandInPowerPi(state=POWER_PANEL)
        self.assertEqual(self.failure(pi), "the Workspace is not on the screen")
        self.assertEqual(pi.steps, [testloop.SYSTEM_STATE_ROUTE])

    def test_an_answer_that_does_not_say_the_pi_switches_off_fails_before_any_wait(self):
        pi = StandInPowerPi(answer=dict(POWER_OFF_ANSWER, **{checks.RUNNING_MEMBER: True}))
        self.assertIn("does not say the Pi switches off", self.failure(pi))
        self.assertEqual(pi.status_asks, 0)

    def test_a_pi_that_restarts_rather_than_switching_off_fails_without_the_hand_step(self):
        pi = StandInPowerPi(restarts=True)
        self.assertIn("did not stay off", self.failure(pi))
        self.assertFalse(pi.restore_asked)

    def test_a_pi_whose_power_is_not_restored_fails_at_the_deadline(self):
        pi = StandInPowerPi(restored_boot=None)
        self.assertIn("its power was not restored", self.failure(pi))
        self.assertNotIn(LOG_READ_STEP, pi.steps)

    def test_a_pi_that_comes_back_with_its_old_boot_fails(self):
        pi = StandInPowerPi(restored_boot=BOOT_BEFORE_POWER_OFF)
        self.assertIn("the boot it had before", self.failure(pi))

    def test_a_log_without_the_answer_taken_before_powering_off_fails(self):
        for log in ([POWER_START, POWER_REQUEST, POWERING_OFF, POWER_CLOSED, POWER_START],
                    [POWER_START, POWER_REQUEST, POWER_CLOSED, REBOOTING, POWER_START],
                    [POWER_START, POWER_START]):
            with self.subTest(log=log):
                pi = StandInPowerPi(log=log)
                self.assertIn("does not show the answer taken before", self.failure(pi))
                self.assertNotIn(WORKSPACE_WAIT, pi.steps)


class AcceptedPowerOffTest(unittest.TestCase):
    """The answers accepted_power_off() takes as the Pi switching off."""

    def test_the_answer_once_nextstep_has_gone(self):
        self.assertTrue(checks.accepted_power_off(json.dumps(POWER_OFF_ANSWER).encode("utf-8")))

    def test_another_state_reason_or_action_is_not_taken(self):
        for change in ({checks.OK_MEMBER: False}, {checks.REASON_MEMBER: "guest.still-shutting-down"},
                       {checks.ACTION_MEMBER: "reboot"}, {checks.RUNNING_MEMBER: True}):
            with self.subTest(change=change):
                self.assertFalse(checks.accepted_power_off(json.dumps(dict(POWER_OFF_ANSWER, **change)).encode()))
        for body in (b"not json", b"[]"):
            with self.subTest(body=body):
                self.assertFalse(checks.accepted_power_off(body))


# The session RestartSignInCheckTest's browser holds, as testloop.another_session() hands it out, a Cookie header.
BROWSER_COOKIE = "previously_session=0123abcd"
# How a stand-in admin refuses a status whose session it does not hold: `403` and the reason
# testloop.REASON_PASSWORD_REQUIRED.
SIGN_IN_STATUS = 403
SIGN_IN_BODY = '{"ok":false,"reason":"%s"}' % testloop.REASON_PASSWORD_REQUIRED
# The sessions a stand-in restart keeps, and how many asks of the status a stand-in Pi answers with its old boot and
# then leaves unanswered after a restart was asked for.
KEPT_SESSIONS = 2
OLD_BOOT_ASKS = 2
SILENT_ASKS = 2
# What RestartSignInCheckTest's stand-ins note among the steps: the Cockpit opened alone, NeXTSTEP shut down from its
# Power panel, the activity stream read, and the browser signed out.
MENU_STEP = "menu"
POWER_OFF_STEP = "power off"
CORES_STEP = "cores"
SIGN_OUT_STEP = "sign out"
# What they note for a wait on the state events: the Switched Off message, and the Cockpit shown or closed.
SWITCHED_OFF_WAIT = "switched off"
MENU_SHOWN = "menu shown"
MENU_CLOSED = "menu closed"


def restart_log_line(text):
    """A line of the Pi's log with TEXT after its time, as the kernel writes one."""
    return "Nov 28 10:00:00.00 %s" % text


class StandInRestartPi:
    """A Pi as the restart-sign-in check meets it: its structured state is STATE, and its status names the boot
    `boot-N`, N one higher after every restart. A restart starts at Space in the Cockpit, as Restart Previously's
    answer, and at the request of checks.PI_REBOOT_ROUTE, whose answer it cuts off. After it the status answers
    OLD_BOOT_ASKS times with the old boot, saying the restart is under way where ANNOUNCES, then SILENT_ASKS times not at
    all, and then with the new boot, or never again where it does not COME_BACK. A Pi that SIGNS_OUT refuses the
    browser's session after the first restart. Its log holds each start's banner, and before each restart the line that
    it keeps KEPT sessions, and after it the line that the new start took back TAKEN; None leaves a line out. STEPS lists
    the routes, keys and stand-ins asked, in order."""

    def __init__(self, state=None, announces=True, signs_out=False, come_back=True, kept=KEPT_SESSIONS,
                 taken=KEPT_SESSIONS):
        self.state = WORKSPACE if state is None else state
        self.announces = announces
        self.signs_out = signs_out
        self.come_back = come_back
        self.kept = kept
        self.taken = taken
        self.boot = 1
        self.old_asks = 0
        self.silent_asks = 0
        self.steps = []
        self.log = [restart_log_line("prvsly: " + KERNEL_BANNER)]

    def restart(self):
        """Begins a restart: the old boot answers OLD_BOOT_ASKS more times, then the Pi is silent and starts anew."""
        self.old_asks, self.silent_asks = OLD_BOOT_ASKS, SILENT_ASKS
        if self.kept is not None:
            self.log.append(restart_log_line("prvsly: the admin keeps %d sessions for the next start" % self.kept))
        self.log.append(restart_log_line("prvsly: " + KERNEL_BANNER))
        if self.taken is not None:
            self.log.append(restart_log_line("admin: Took back %d sessions the restart kept" % self.taken))

    def status_answer(self):
        """The status the browser's next ask gets, or raises what the Pi answers it with while it restarts."""
        if self.old_asks:
            self.old_asks -= 1
            power = checks.POWER_RESTART if self.announces else None
            return {checks.BOOT_MEMBER: "boot-%d" % self.boot, checks.POWER_MEMBER: power}
        if self.silent_asks or (self.boot > 1 and not self.come_back):
            self.silent_asks = max(0, self.silent_asks - 1)
            if not self.silent_asks:
                self.boot += 1
            raise testloop.NoAnswer("GET %s: [Errno 61] Connection refused" % testloop.STATUS_ROUTE)
        if self.signs_out and self.boot > 1:
            raise testloop.Refused("GET", testloop.STATUS_ROUTE, SIGN_IN_STATUS, SIGN_IN_BODY)
        return {checks.BOOT_MEMBER: "boot-%d" % self.boot, checks.POWER_MEMBER: None}

    def exchange(self, host, path, data=None, method="GET", timeout=None, repeatable=None, headers=None,
                 answer_seconds=None):
        """testloop.exchange(): the browser's status, the page's restart and the browser's signing out."""
        if (headers or {}).get("Cookie") != BROWSER_COOKIE:
            raise AssertionError("a request for %s without the browser's session" % path)
        self.steps.append(path)
        if path == testloop.STATUS_ROUTE:
            return json.dumps(self.status_answer()).encode("utf-8"), {}
        if path == checks.PI_REBOOT_ROUTE:
            self.restart()
            raise testloop.NoAnswer("POST %s: [Errno 54] Connection reset by peer" % path)
        if path == testloop.SESSION_END_ROUTE:
            self.steps[-1] = SIGN_OUT_STEP
            return b"{}", {}
        raise AssertionError("an unexpected request for %s" % path)

    def key(self, host, usage):
        """testloop.key(): noted among the steps; Space answers Restart Previously's question and restarts."""
        self.steps.append(usage)
        if usage == testloop.USAGE_SPACE:
            self.restart()

    def wait_on_state_stream(self, host, who, holds, seconds, failure):
        """checks.wait_on_state_stream(): the wait for the Switched Off message is noted among the steps, and any
        other is unexpected."""
        if holds is not testloop.next_switched_off:
            raise AssertionError("an unexpected wait on the state events: %s" % failure)
        self.steps.append(SWITCHED_OFF_WAIT)

    def stand_ins(self):
        """The names of testloop and checks that this Pi answers, with what answers each."""
        return ((testloop, "exchange", self.exchange), (testloop, "key", self.key),
                (checks, "wait_on_state_stream", self.wait_on_state_stream),
                (checks, "wait_for_menu",
                 lambda host, shown, seconds=None: self.steps.append(MENU_SHOWN if shown else MENU_CLOSED)),
                (testloop, "another_session", lambda host: BROWSER_COOKIE),
                (testloop, "status", lambda host: {"model": PI_MODEL}),
                (testloop, "system_state", lambda host: self.state),
                (testloop, "read_log", lambda host: log_text(*self.log)),
                (testloop, "read_older_log", lambda host: ""),
                (checks, "open_menu_alone", lambda host: self.steps.append(MENU_STEP)),
                (checks, "power_off", lambda host, who: self.steps.append(POWER_OFF_STEP)),
                (checks, "wait_for_workspace", lambda host, who: self.steps.append(WORKSPACE_WAIT)),
                (checks, "read_cores", lambda host: self.steps.append(CORES_STEP)),
                (checks, "power_off_answer_seconds", lambda: QUICK_SECONDS),
                (testloop, "RESTART_WAIT_SECONDS", QUICK_SECONDS))


class RestartSignInCheckTest(QuickWaits):
    """The restart-sign-in check against a StandInRestartPi, with its waits shortened to QUICK_SECONDS."""

    def run_check(self, pi):
        """check_restart_sign_in() on PI, a StandInRestartPi, for SESSION; returns its line."""
        with contextlib.ExitStack() as stack:
            for module, name, value in pi.stand_ins():
                stack.enter_context(unittest.mock.patch.object(module, name, value))
            return checks.check_restart_sign_in(PI, SESSION)

    def failure(self, pi):
        """The message check_restart_sign_in() fails with on PI."""
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check(pi)
        return str(raised.exception)

    def test_a_browser_stays_signed_in_through_the_three_restarts(self):
        pi = StandInRestartPi()
        line = self.run_check(pi)
        self.assertEqual(line.count("still signed in, %d sessions kept" % KEPT_SESSIONS), 3)
        restarts = [step for step in pi.steps if step in (MENU_STEP, POWER_OFF_STEP, checks.PI_REBOOT_ROUTE)]
        self.assertEqual(restarts, [MENU_STEP, MENU_STEP, POWER_OFF_STEP, checks.PI_REBOOT_ROUTE])
        self.assertEqual(pi.steps.count(WORKSPACE_WAIT), 3)
        self.assertEqual(pi.steps.count(CORES_STEP), 3)
        self.assertEqual(pi.steps[-1], SIGN_OUT_STEP)

    def test_restart_previously_answers_its_question_with_the_button_after_cancel(self):
        pi = StandInRestartPi()
        self.run_check(pi)
        opened = pi.steps.index(MENU_STEP)
        keys = testloop.keys_to_open(testloop.ENTRY_RESTART_PREVIOUSLY, testloop.fan_connector(PI_MODEL))
        self.assertEqual(pi.steps[opened + 1:opened + len(keys) + 3],
                         keys + [testloop.USAGE_TAB, testloop.USAGE_SPACE])

    def test_the_switched_off_next_restarts_through_one_f12_from_its_message(self):
        """An Escape or a closed menu while the Switched Off message shows switches the NeXT on again, so the menu is
        left alone with no entry lit before the Power panel, and opened from the message with F12 alone."""
        pi = StandInRestartPi()
        self.run_check(pi)
        off = pi.steps.index(POWER_OFF_STEP)
        keys = testloop.keys_to_open(testloop.ENTRY_RESTART_PREVIOUSLY, testloop.fan_connector(PI_MODEL))
        self.assertEqual(pi.steps[off - 3:off], [MENU_STEP, testloop.USAGE_ESCAPE, MENU_CLOSED])
        self.assertEqual(pi.steps[off + 1:off + len(keys) + 6],
                         [SWITCHED_OFF_WAIT, testloop.USAGE_F12, MENU_SHOWN] + keys
                         + [testloop.USAGE_TAB, testloop.USAGE_SPACE])

    def test_a_new_boot_that_asks_the_browser_to_sign_in_fails_and_still_signs_out(self):
        pi = StandInRestartPi(signs_out=True)
        self.assertEqual(self.failure(pi), "%s asks the browser to sign in again" % PI)
        self.assertEqual(pi.steps[-1], SIGN_OUT_STEP)
        self.assertNotIn(WORKSPACE_WAIT, pi.steps)

    def test_a_restart_from_the_menu_that_the_status_does_not_announce_fails(self):
        pi = StandInRestartPi(announces=False)
        self.assertIn("said %s %r" % (checks.POWER_MEMBER, checks.POWER_RESTART), self.failure(pi))

    def test_a_restart_whose_log_keeps_no_sessions_or_takes_back_another_count_fails(self):
        for kept, taken, message in ((None, KEPT_SESSIONS, "does not say the restart kept"),
                                     (KEPT_SESSIONS, None, "took back None"),
                                     (KEPT_SESSIONS, KEPT_SESSIONS - 1, "took back %d" % (KEPT_SESSIONS - 1))):
            with self.subTest(kept=kept, taken=taken):
                pi = StandInRestartPi(kept=kept, taken=taken)
                self.assertIn(message, self.failure(pi))
                self.assertNotIn(WORKSPACE_WAIT, pi.steps)

    def test_no_restart_is_asked_for_without_the_workspace(self):
        pi = StandInRestartPi(state=POWER_PANEL)
        self.assertEqual(self.failure(pi), "the Workspace is not on the screen")
        self.assertNotIn(MENU_STEP, pi.steps)

    def test_a_pi_that_does_not_come_back_fails_at_the_deadline(self):
        pi = StandInRestartPi(come_back=False)
        self.assertIn("did not answer with a new boot within", self.failure(pi))


# The count a stand-in Pi of StartGuardCheckTest's limit leaves the admin off at, and the seconds its boot with the
# admin off runs: `2` and `0`, so a stand-in's silence of any length is long enough.
GUARD_LIMIT = 2
GUARD_PROOF_SECONDS = 0
# What StartGuardCheckTest's stand-ins note among the steps besides the routes: a wait for a new boot.
NEW_BOOT_WAIT = "new boot"
# The silent asks a stand-in Pi of StartGuardCheckTest answers None to in its boot with the admin off: `3`.
OFF_BOOT_SILENT_ASKS = 3
# A start's banner (testloop.START_BANNER_MARK) in a stand-in Pi's log.
GUARD_BANNER = logged("prvsly", "Previously 0.9.0 (abc1234, test build)")
# What the start-guard check looks for in a boot with the admin left off after GUARD_LIMIT starts, in order, and the
# lines that boot logs, which hold them.
OFF_BOOT_TEXTS = [checks.ADMIN_LEFT_OFF_FORMAT % GUARD_LIMIT, checks.OFF_BOOT_CLEARED_FORMAT % GUARD_PROOF_SECONDS,
                  checks.OFF_BOOT_RESTART_LINE]
OFF_BOOT_LINES = [logged("admin", OFF_BOOT_TEXTS[0] + "; it starts again at the next boot"),
                  logged("admin", OFF_BOOT_TEXTS[1] + ": it starts again at the next boot"),
                  logged("admin", OFF_BOOT_TEXTS[2])]


def guard_log(off_boot_lines):
    """A Pi's log of a boot with the admin off whose lines are OFF_BOOT_LINES, between the banners of the boot before it
    and the boot after it, as one text with a line end after every line."""
    return "\n".join([GUARD_BANNER, logged("admin", "HTTP admin listening on port 8810"), GUARD_BANNER]
                     + off_boot_lines + [GUARD_BANNER]) + "\n"


class StandInGuardPi:
    """A Pi as the start-guard check meets it: the structured state says STATE, its status names the boot it runs, and
    the restart that keeps the count answers COUNTS in turn, each restart one boot further. Once it answered a count at
    GUARD_LIMIT or above, its status answers None OFF_BOOT_SILENT_ASKS times and then the boot after the off boot,
    AFTER_OFF_BOOT, which stays None for none. Its current log is LOG and its older log OLDER. STEPS lists the routes
    asked and the waits in order."""

    def __init__(self, counts=(0, 1, 2), state=None, log=None, older="", after_off_boot="boot-after-off"):
        self.counts = list(counts)
        self.state = WORKSPACE if state is None else state
        self.log = guard_log(OFF_BOOT_LINES) if log is None else log
        self.older = older
        self.after_off_boot = after_off_boot
        self.boot = 0
        self.off = False
        self.silent_asks = 0
        self.steps = []

    def request(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the structured state, the status, and the next count of COUNTS for the restart."""
        self.steps.append(path)
        if path == testloop.SYSTEM_STATE_ROUTE:
            return json.dumps(self.state).encode("utf-8")
        if path == testloop.STATUS_ROUTE:
            return json.dumps({checks.BOOT_MEMBER: "boot-%d" % self.boot}).encode("utf-8")
        if path == checks.KEEPING_STARTS_ROUTE:
            if repeatable is not False:
                raise AssertionError("the restart that keeps the count is sent as repeatable")
            starts = self.counts.pop(0)
            self.off = isinstance(starts, int) and starts >= GUARD_LIMIT
            return json.dumps({checks.STARTS_MEMBER: starts}).encode("utf-8")
        raise AssertionError("an unexpected request for %s" % path)

    def wait_for_new_boot(self, host, boot_before):
        """testloop.wait_for_new_boot(): the Pi's next boot, noted among the steps."""
        if boot_before != "boot-%d" % self.boot:
            raise AssertionError("the wait for a new boot names %s, not the boot before the restart" % boot_before)
        self.steps.append(NEW_BOOT_WAIT)
        self.boot += 1

    def status_once(self, host):
        """testloop.status_once(): None for OFF_BOOT_SILENT_ASKS asks of the off boot, then AFTER_OFF_BOOT."""
        if not self.off:
            raise AssertionError("the status is asked once at a time before the boot with the admin off")
        self.silent_asks += 1
        if self.silent_asks <= OFF_BOOT_SILENT_ASKS or self.after_off_boot is None:
            return None
        return {checks.BOOT_MEMBER: self.after_off_boot}

    def read_log(self, host):
        """testloop.read_log(): LOG."""
        self.steps.append(LOG_READ_STEP)
        return self.log

    def read_older_log(self, host):
        """testloop.read_older_log(): OLDER."""
        return self.older

    def wait_for_workspace(self, host, who):
        """checks.wait_for_workspace(): noted among the steps."""
        self.steps.append(WORKSPACE_WAIT)


class StartGuardCheckTest(QuickWaits):
    """The start-guard check against a StandInGuardPi, with its limit GUARD_LIMIT, its off boot GUARD_PROOF_SECONDS
    long, and its wait for the off boot shortened to QUICK_SECONDS. The check runs on a FakeClock that only its sleeps
    move, so the deadline of wait_through_off_boot() counts the stand-in's asks and never the runner's speed."""

    def setUp(self):
        super().setUp()
        clock = FakeClock()
        for module, name, value in ((checks, "start_guard_numbers", lambda: (GUARD_LIMIT, GUARD_PROOF_SECONDS)),
                                    (checks, "power_off_answer_seconds", lambda: 0),
                                    (testloop, "RESTART_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks.time, "monotonic", clock.now), (checks.time, "sleep", clock.sleep)):
            quick = unittest.mock.patch.object(module, name, value)
            quick.start()
            self.addCleanup(quick.stop)

    def run_check(self, pi):
        """check_start_guard() on PI, a StandInGuardPi, for SESSION; returns its line."""
        with contextlib.ExitStack() as stack:
            for module, name in ((testloop, "request"), (testloop, "status_once"), (testloop, "read_log"),
                                 (testloop, "read_older_log"), (testloop, "wait_for_new_boot"),
                                 (checks, "wait_for_workspace")):
                stack.enter_context(unittest.mock.patch.object(module, name, getattr(pi, name)))
            stack.enter_context(unittest.mock.patch.object(testloop, "system_state",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.SYSTEM_STATE_ROUTE))))
            stack.enter_context(unittest.mock.patch.object(testloop, "status",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.STATUS_ROUTE))))
            return checks.check_start_guard(PI, SESSION)

    def failure(self, pi):
        """The message check_start_guard() fails with on PI."""
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check(pi)
        return str(raised.exception)

    def test_counts_up_to_the_limit_then_an_off_boot_then_the_workspace_hold(self):
        pi = StandInGuardPi()
        line = self.run_check(pi)
        self.assertIn("the count kept at 0, 1, 2 through 3 restarts", line)
        self.assertIn("left off after 2 starts", line)
        restart = [testloop.STATUS_ROUTE, checks.KEEPING_STARTS_ROUTE]
        self.assertEqual(pi.steps, [testloop.SYSTEM_STATE_ROUTE] + restart + [NEW_BOOT_WAIT, WORKSPACE_WAIT]
                         + restart + [NEW_BOOT_WAIT, WORKSPACE_WAIT] + restart + [LOG_READ_STEP, WORKSPACE_WAIT])

    def test_a_pi_whose_count_starts_at_one_needs_one_restart_less(self):
        line = self.run_check(StandInGuardPi(counts=(1, 2)))
        self.assertIn("the count kept at 1, 2 through 2 restarts", line)

    def test_no_restart_is_asked_for_without_the_workspace(self):
        pi = StandInGuardPi(state=POWER_PANEL)
        self.assertEqual(self.failure(pi), "the Workspace is not on the screen")
        self.assertEqual(pi.steps, [testloop.SYSTEM_STATE_ROUTE])

    def test_a_count_that_went_back_to_none_before_a_restart_fails_at_once(self):
        pi = StandInGuardPi(counts=(0, 1, 1))
        self.assertIn("was 1 at the boot after a restart that kept 1, not 2", self.failure(pi))
        self.assertEqual(pi.steps.count(checks.KEEPING_STARTS_ROUTE), 3)
        self.assertEqual(pi.silent_asks, 0)

    def test_an_answer_without_a_count_fails(self):
        pi = StandInGuardPi(counts=("two",))
        self.assertIn("answered no count", self.failure(pi))

    def test_a_pi_that_answers_again_too_soon_fails(self):
        pi = StandInGuardPi()
        with unittest.mock.patch.object(checks, "start_guard_numbers", lambda: (GUARD_LIMIT, 3600)):
            self.assertIn("so its admin was not left off", self.failure(pi))
        self.assertNotIn(LOG_READ_STEP, pi.steps)

    def test_a_pi_that_does_not_come_back_fails_at_the_deadline(self):
        pi = StandInGuardPi(after_off_boot=None)
        self.assertIn("did not answer with a new boot within", self.failure(pi))
        self.assertNotIn(LOG_READ_STEP, pi.steps)

    def test_a_log_without_a_line_of_the_off_boot_fails_and_names_it(self):
        for missing in range(len(OFF_BOOT_LINES)):
            with self.subTest(missing=missing):
                lines = OFF_BOOT_LINES[:missing] + OFF_BOOT_LINES[missing + 1:]
                pi = StandInGuardPi(log=guard_log(lines))
                self.assertIn("does not hold %r" % OFF_BOOT_TEXTS[missing], self.failure(pi))
                self.assertEqual(pi.steps[-1], LOG_READ_STEP)

    def test_the_off_boot_is_read_across_both_logs(self):
        whole = guard_log(OFF_BOOT_LINES)
        cut = whole.index(OFF_BOOT_LINES[1])
        self.run_check(StandInGuardPi(log=whole[cut:], older=whole[:cut]))


class PreviousStartTextTest(unittest.TestCase):
    """The text of the start before the last that previous_start_text() finds in the two logs."""

    def test_the_lines_between_the_last_two_banners(self):
        self.assertEqual(checks.previous_start_text(guard_log(["a", "b"]), ""), "%s\na\nb\n" % GUARD_BANNER)

    def test_fewer_than_two_banners_fail(self):
        for current, older in (("", ""), (GUARD_BANNER + "\nx\n", "")):
            with self.subTest(current=current):
                with self.assertRaises(checks.CheckFailed):
                    checks.previous_start_text(current, older)


class StartGuardNumbersTest(unittest.TestCase):
    """The start guard's numbers as this tree's header defines them."""

    def test_the_limit_is_a_count_and_the_proof_is_seconds(self):
        limit, proof = checks.start_guard_numbers()
        self.assertIsInstance(limit, int)
        self.assertGreater(limit, 0)
        self.assertGreater(proof, 0)


class FakeClock:
    """A clock for a test that moves only when told: NOW() is checks.time.monotonic(), SLEEP() checks.time.sleep(), and
    ADVANCE() moves it on by the seconds given."""

    def __init__(self):
        self.seconds = 0.0

    def now(self):
        """The clock's time, in seconds."""
        return self.seconds

    def sleep(self, seconds):
        """Moves the clock on by SECONDS, as the sleep it stands in for would."""
        self.seconds += seconds

    advance = sleep


# The age StandInKioskPi's status gives for its NeXT after the restart, in seconds: `60`, well below the kiosk's
# kBootedAfterSeconds, as the Workspace showed 47 to 61 s after a start on next4, next5 and next500 (2026-11-26).
YOUNG_NEXT_SECONDS = 60
# How long StandInKioskPi's stop takes on its clock where it gives the power key at once, in seconds: `20`, and where
# it holds the key back until its NeXT is kBootedAfterSeconds old and then shuts down, in seconds: `140`.
PROMPT_STOP_SECONDS = 20
HELD_BACK_STOP_SECONDS = 140
# The answer the admin gives a kiosk request once NeXTSTEP shut itself down (EmulatorRoutes::Report() in
# interface/admin-emulator/emulator_routes.cpp, kReasonShutItselfDown in interface/admin-emulator/kiosk.hpp), and the
# one a stop whose NeXTSTEP did not go in time gives (kReasonStillShuttingDown there).
KIOSK_DONE = {checks.OK_MEMBER: True, checks.REASON_MEMBER: "guest.shut-itself-down"}
KIOSK_TIMED_OUT = {checks.OK_MEMBER: False, checks.REASON_MEMBER: "guest.still-shutting-down"}
# Where StandInKioskPi's text cursor blinks, as checks.blinking_cursor() gives it: 1 by 15 pixels.
FINDER_CURSOR = (503, 383, 504, 398)


class StandInKioskPi:
    """A Pi as the kiosk-stop check meets it: the structured state is STATE, the admin's restart and start answer
    KIOSK_DONE, its stop STOP_ANSWER after STOP_SECONDS on CLOCK, its status gives the NeXT's AGE, and its screen shows
    CURSOR (checks.blinking_cursor()). STEPS lists the routes asked and the waits for the Workspace in order."""

    def __init__(self, clock, state=None, age=YOUNG_NEXT_SECONDS, stop_seconds=PROMPT_STOP_SECONDS,
                 stop_answer=None, cursor=FINDER_CURSOR):
        self.clock = clock
        self.state = WORKSPACE if state is None else state
        self.age = age
        self.stop_seconds = stop_seconds
        self.stop_answer = KIOSK_DONE if stop_answer is None else stop_answer
        self.cursor = cursor
        self.steps = []

    def request(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """testloop.request(): the structured state, the status and the kiosk's three routes."""
        self.steps.append(path)
        if path == testloop.SYSTEM_STATE_ROUTE:
            return json.dumps(self.state).encode("utf-8")
        if path == testloop.STATUS_ROUTE:
            return json.dumps({checks.NEXT_AGE_MEMBER: self.age}).encode("utf-8")
        if path == checks.KIOSK_STOP_ROUTE:
            self.clock.advance(self.stop_seconds)
            return json.dumps(self.stop_answer).encode("utf-8")
        if path in (checks.KIOSK_RESTART_ROUTE, checks.KIOSK_START_ROUTE):
            return json.dumps(KIOSK_DONE).encode("utf-8")
        raise AssertionError("an unexpected request for %s" % path)

    def blinking_cursor(self, host, folder):
        """checks.blinking_cursor(): CURSOR."""
        return self.cursor

    def wait_for_workspace(self, host, who):
        """checks.wait_for_workspace(): noted among the steps."""
        self.steps.append(WORKSPACE_WAIT)


# The steps of a kiosk-stop check that gets to its stop: the state, the restart, the Workspace, the NeXT's age, the
# stop, the start and the Workspace again.
KIOSK_STOP_STEPS = [testloop.SYSTEM_STATE_ROUTE, checks.KIOSK_RESTART_ROUTE, WORKSPACE_WAIT, testloop.STATUS_ROUTE,
                    checks.KIOSK_STOP_ROUTE, checks.KIOSK_START_ROUTE, WORKSPACE_WAIT]


class KioskStopCheckTest(unittest.TestCase):
    """The kiosk-stop check against a StandInKioskPi on a FakeClock."""

    def run_check(self, pi):
        """check_kiosk_stop() on PI, a StandInKioskPi, for SESSION; returns its line."""
        with contextlib.ExitStack() as stack:
            for module, name, value in ((testloop, "request", pi.request),
                                        (checks, "blinking_cursor", pi.blinking_cursor),
                                        (checks, "wait_for_workspace", pi.wait_for_workspace),
                                        (checks, "lease_kept", lambda host, who: contextlib.nullcontext()),
                                        (checks.time, "monotonic", pi.clock.now)):
                stack.enter_context(unittest.mock.patch.object(module, name, value))
            stack.enter_context(unittest.mock.patch.object(testloop, "system_state",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.SYSTEM_STATE_ROUTE))))
            stack.enter_context(unittest.mock.patch.object(testloop, "status",
                                                           lambda host: json.loads(pi.request(
                                                               host, testloop.STATUS_ROUTE))))
            return checks.check_kiosk_stop(PI, SESSION)

    def failure(self, pi):
        """The message check_kiosk_stop() fails with on PI."""
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check(pi)
        return str(raised.exception)

    def test_a_stop_that_gives_the_power_key_at_the_workspace_holds(self):
        pi = StandInKioskPi(FakeClock())
        line = self.run_check(pi)
        self.assertIn("the stop answered after %d s" % PROMPT_STOP_SECONDS, line)
        self.assertEqual(pi.steps, KIOSK_STOP_STEPS)

    def test_a_stop_that_holds_the_power_key_back_fails_and_the_next_comes_back(self):
        pi = StandInKioskPi(FakeClock(), stop_seconds=HELD_BACK_STOP_SECONDS)
        self.assertIn("held the power key back", self.failure(pi))
        self.assertEqual(pi.steps, KIOSK_STOP_STEPS)

    def test_a_stop_that_does_not_finish_fails_with_its_answer_and_the_next_comes_back(self):
        pi = StandInKioskPi(FakeClock(), stop_answer=KIOSK_TIMED_OUT)
        self.assertIn(KIOSK_TIMED_OUT[checks.REASON_MEMBER], self.failure(pi))
        self.assertEqual(pi.steps, KIOSK_STOP_STEPS)

    def test_no_stop_is_sent_without_a_blinking_cursor(self):
        pi = StandInKioskPi(FakeClock(), cursor=None)
        self.assertIn("no text cursor blinks", self.failure(pi))
        self.assertNotIn(checks.KIOSK_STOP_ROUTE, pi.steps)

    def test_no_stop_is_sent_to_a_next_that_counts_as_started(self):
        booted_after = int(checks.header_number(checks.KIOSK_HEADER, checks.BOOTED_AFTER_NAME))
        pi = StandInKioskPi(FakeClock(), age=booted_after)
        self.assertIn("not younger than %d s" % booted_after, self.failure(pi))
        self.assertNotIn(checks.KIOSK_STOP_ROUTE, pi.steps)

    def test_no_request_is_sent_without_the_workspace(self):
        pi = StandInKioskPi(FakeClock(), state=POWER_PANEL)
        self.assertEqual(self.failure(pi), "the Workspace is not on the screen")
        self.assertEqual(pi.steps, [testloop.SYSTEM_STATE_ROUTE])


# A difference between two screenshots as checks.differences() gives it where nothing changed, and where a window the
# size of the File Viewer changed.
NO_DIFFERENCE = (0, None)
WINDOW_DIFFERENCE = (300000, (368, 154, 972, 755))


class BlinkingCursorTest(unittest.TestCase):
    """blinking_cursor() against screenshots whose differences are given in order, on a FakeClock."""

    def cursor(self, found):
        """What blinking_cursor() gives where checks.differences() gives FOUND in order, NO_DIFFERENCE after them, and
        how many screenshots it took."""
        clock = FakeClock()
        answers = iter(found)
        shots = []
        with contextlib.ExitStack() as stack:
            for module, name, value in (
                    (testloop, "screenshot", lambda host: shots.append(host) or b""),
                    (checks, "screen_only", lambda ppm: ppm),
                    (checks, "differences", lambda first, second, folder, masks=(): next(answers, NO_DIFFERENCE)),
                    (checks.time, "monotonic", clock.now), (checks.time, "sleep", clock.sleep)):
                stack.enter_context(unittest.mock.patch.object(module, name, value))
            return checks.blinking_cursor(PI, "/unused"), len(shots)

    def test_a_cursor_sized_difference_is_the_cursor(self):
        self.assertEqual(self.cursor([NO_DIFFERENCE, (15, FINDER_CURSOR)]), (FINDER_CURSOR, 3))

    def test_a_larger_difference_is_no_cursor(self):
        box, _ = self.cursor([WINDOW_DIFFERENCE, (15, FINDER_CURSOR)])
        self.assertEqual(box, FINDER_CURSOR)
        self.assertEqual(self.cursor([WINDOW_DIFFERENCE])[0], None)

    def test_a_still_screen_has_no_cursor_after_the_look(self):
        box, shots = self.cursor([])
        self.assertIsNone(box)
        self.assertEqual(shots, 1 + int(checks.CURSOR_LOOK_SECONDS / checks.CURSOR_LOOK_EVERY_SECONDS))


# What NetworkTest's stand-in for checks.saved_evidence() says, as the clause a failure of the network check ends with.
KEPT_LOG_CLAUSE = "the Pi's log since its start in /kept/log.txt"


class NetworkTest(QuickWaits):
    """The network check waits for the log since the start to hold the line of the name's answer and the line of the
    clock, and says which of them is missing. The log is played by a stand-in that READS counts."""

    def setUp(self):
        super().setUp()
        self.reads = 0
        self.logs = [log_text(OTHER_LINE, NAME_LINE, CLOCK_LINE)]
        self.kept = []
        for module, name, value in ((testloop, "log_since_start", self.next_log),
                                    (checks, "NETWORK_LINES_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "saved_evidence", self.keep_log)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def keep_log(self, host, name):
        """Stands in for checks.saved_evidence(): notes HOST and NAME in KEPT and says where the log would be kept."""
        self.kept.append((host, name))
        return KEPT_LOG_CLAUSE

    def next_log(self, host):
        """The next of LOGS, the last one over and over, as the log since the start that HOST gives."""
        self.reads += 1
        return self.logs.pop(0) if len(self.logs) > 1 else self.logs[0]

    def failure(self):
        """The message check_network() fails with, which it reaches within the deadline."""
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_network(PI)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        return str(raised.exception)

    def test_a_log_with_both_lines_holds(self):
        self.assertEqual(checks.check_network(PI), "answers to its name and its clock is set from NTP")
        self.assertEqual(self.reads, 1)
        self.assertEqual(self.kept, [])

    def test_a_failure_keeps_the_log_and_says_where(self):
        self.logs = [log_text(OTHER_LINE, NAME_LINE)]
        message = self.failure()
        self.assertTrue(message.endswith("; " + KEPT_LOG_CLAUSE), message)
        self.assertEqual(self.kept, [(PI, checks.NETWORK_STEP)])

    def test_a_log_without_the_names_line_fails_after_the_wait_and_says_so(self):
        self.logs = [log_text(OTHER_LINE, CLOCK_LINE)]
        message = self.failure()
        self.assertIn("does not answer to its name", message)
        self.assertNotIn("NTP", message)
        self.assertGreater(self.reads, 1)

    def test_a_log_without_the_clocks_line_fails_after_the_wait_and_says_so(self):
        self.logs = [log_text(OTHER_LINE, NAME_LINE)]
        message = self.failure()
        self.assertIn("not set from NTP", message)
        self.assertNotIn("its name", message)

    def test_a_log_with_neither_line_says_both(self):
        self.logs = [log_text(OTHER_LINE)]
        message = self.failure()
        self.assertIn("its name", message)
        self.assertIn("NTP", message)

    def test_lines_that_appear_on_a_later_reading_pass(self):
        self.logs = [log_text(OTHER_LINE), log_text(OTHER_LINE, NAME_LINE), log_text(OTHER_LINE, NAME_LINE, CLOCK_LINE)]
        passes = len(self.logs)
        checks.check_network(PI)
        self.assertEqual(self.reads, passes)


class KernelTest(QuickWaits):
    """--kernel refuses a kernel the Pi would not take before anything on it changes, and stops with the Pi's log kept
    and the NeXT started again where the kernel does not go onto the Pi after the shutdown or does not start on it.
    The logs the stand-ins keep go into the test's folder."""

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        logs = tempfile.TemporaryDirectory()
        self.addCleanup(logs.cleanup)
        self.logs_folder = logs.name
        self.calls = []
        for module, name, value in (
                (testloop, "status", lambda host: {"model": PI_MODEL, "commit": KERNEL_COMMIT}),
                (checks, "power_off", lambda host, who: self.calls.append("power_off")),
                (checks, "start_next", lambda host, who: self.calls.append("start_next") or SWITCH_ON_SECONDS),
                (checks, "wait_for_workspace", lambda host, who: self.calls.append("workspace")),
                (checks, "wait_for_quiet", lambda host: self.calls.append("quiet") or 0),
                (testloop, "system_state", lambda host: SWITCHED_OFF),
                (testloop, "log_since_start", lambda host: log_text(OTHER_LINE)),
                (testloop, "put", lambda host, path: self.calls.append("put")),
                (testloop, "key", lambda host, usage: self.calls.append(usage)),
                (tempfile, "tempdir", logs.name)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def kernel(self, name, banner=KERNEL_BANNER, test_build=True):
        """A kernel named NAME in the test's folder, with BANNER, KERNEL_BANNER by default, and its path: a test
        build, which holds kernel_build.TEST_ENDPOINT, where TEST_BUILD, the default, and a release otherwise."""
        path = os.path.join(self.folder, name)
        with open(path, "wb") as kernel_file:
            kernel_file.write(b"\x00ELF " + banner.encode("ascii") + b"\x00"
                              + (checks.kernel_build.TEST_ENDPOINT if test_build else b""))
        return path

    def restart(self, outcome):
        """Has testloop.restart() raise OUTCOME where it is an error and return it otherwise, recording its expected
        commit."""
        def restart(host, expected_git=None):
            self.calls.append(("restart", expected_git))
            if isinstance(outcome, Exception):
                raise outcome
            return outcome
        patched = unittest.mock.patch.object(testloop, "restart", restart)
        patched.start()
        self.addCleanup(patched.stop)

    def run_main(self, *arguments):
        """main() on PI for SESSION with ARGUMENTS, a held lease, and checks that hold. Returns its exit code, the checks
        it ran, as (host, who, name), and what it printed on stdout and on stderr."""
        printed, errors = io.StringIO(), io.StringIO()
        with unittest.mock.patch.object(testloop, "require_lease"), \
                unittest.mock.patch.object(checks, "run_check", return_value=(True, "held")) as checked, \
                contextlib.redirect_stdout(printed), contextlib.redirect_stderr(errors):
            returned = checks.main([PI, *arguments, testloop.WHO_OPTION, SESSION])
        return returned, [tuple(call.args) for call in checked.call_args_list], printed.getvalue(), errors.getvalue()

    def test_a_kernel_the_pi_does_not_load_is_refused_before_anything_changes(self):
        self.restart({"commit": KERNEL_COMMIT})
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.put_kernel(PI, self.kernel(UNLOADED_KERNEL), SESSION, True)
        self.assertIn(LOADED_KERNEL, str(raised.exception))
        self.assertIn("nothing on %s changed" % PI, str(raised.exception))
        self.assertEqual(self.calls, [])

    def test_a_kernel_built_from_uncommitted_changes_is_refused_before_anything_reaches_the_pi(self):
        self.restart({"commit": KERNEL_COMMIT})
        with unittest.mock.patch.object(testloop, "status") as asked, \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.put_kernel(PI, self.kernel(LOADED_KERNEL, DIRTY_KERNEL_BANNER), SESSION, True)
        self.assertIn(DIRTY_KERNEL_BANNER, str(raised.exception))
        self.assertIn("nothing on %s changed" % PI, str(raised.exception))
        asked.assert_not_called()
        self.assertEqual(self.calls, [])

    def test_a_release_kernel_is_refused_before_anything_reaches_the_pi(self):
        self.restart({"commit": KERNEL_COMMIT})
        with unittest.mock.patch.object(testloop, "status") as asked, \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.put_kernel(PI, self.kernel(LOADED_KERNEL, test_build=False), SESSION, True)
        self.assertIn("not a test build", str(raised.exception))
        self.assertIn(testloop.TEST_BUILD_COMMAND, str(raised.exception))
        self.assertIn("nothing on %s changed" % PI, str(raised.exception))
        asked.assert_not_called()
        self.assertEqual(self.calls, [])

    def test_a_missing_kernel_is_refused_before_anything_changes(self):
        with self.assertRaises(checks.CheckFailed):
            checks.put_kernel(PI, os.path.join(self.folder, LOADED_KERNEL), SESSION, True)
        self.assertEqual(self.calls, [])

    def failed_main(self, kernel):
        """What main() exits with and prints on stderr for KERNEL and the cores check, which must not run."""
        errors = io.StringIO()
        with unittest.mock.patch.object(testloop, "require_lease"), \
                unittest.mock.patch.object(checks, "run_check") as checked, contextlib.redirect_stderr(errors):
            returned = checks.main([PI, checks.KERNEL_OPTION, kernel, "cores", testloop.WHO_OPTION, SESSION])
        checked.assert_not_called()
        return returned, errors.getvalue()

    def test_a_kernel_that_does_not_go_on_starts_the_next_again_and_runs_no_check(self):
        self.restart(testloop.TestLoopError("%s did not come back within 120 s" % PI))
        returned, errors = self.failed_main(self.kernel(LOADED_KERNEL))
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "start_next"])
        for clause in ("did not go onto", "did not come back", "the Pi's log since its start in", "started again",
                       "no check ran"):
            self.assertIn(clause, errors)

    def test_a_kernel_whose_start_does_not_show_the_workspace_starts_the_next_again_and_runs_no_check(self):
        self.restart({"commit": KERNEL_COMMIT})

        def hangs(host, who):
            self.calls.append("workspace")
            raise checks.CheckFailed("the NeXT did not run with its Workspace shown within 900 s")

        with unittest.mock.patch.object(checks, "wait_for_workspace", hangs), \
                unittest.mock.patch.object(testloop, "system_state", return_value=next_state()):
            returned, errors = self.failed_main(self.kernel(LOADED_KERNEL))
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "workspace", "start_next"])
        for clause in ("did not start on", "did not run with its Workspace shown", "the Pi's log since its start in",
                       "started again", "no check ran"):
            self.assertIn(clause, errors)

    def kept_evidence(self):
        """The names of the files kept in the folders of the test's logs, sorted."""
        return sorted(name for folder, _, names in os.walk(self.logs_folder) for name in names)

    def test_a_start_that_does_not_come_to_rest_keeps_the_state_and_the_log_before_the_next_starts_again(self):
        self.restart({"commit": KERNEL_COMMIT})
        kept_when_started = []

        def starts_again(host, who):
            kept_when_started.extend(self.kept_evidence())
            return SWITCH_ON_SECONDS

        def hangs(host, who):
            raise checks.CheckFailed("the NeXT did not run with its Workspace shown within 900 s")

        with unittest.mock.patch.object(checks, "wait_for_workspace", hangs), \
                unittest.mock.patch.object(checks, "start_next", starts_again), \
                unittest.mock.patch.object(testloop, "system_state", return_value=next_state()):
            self.failed_main(self.kernel(LOADED_KERNEL))
        self.assertEqual(len(kept_when_started), 2, kept_when_started)
        self.assertTrue(kept_when_started[0].endswith(checks.LOG_FILE_FORMAT % ""), kept_when_started)
        self.assertTrue(kept_when_started[1].endswith(checks.STATE_FILE_FORMAT % ""), kept_when_started)

    def test_a_start_whose_admin_does_not_answer_keeps_the_log_and_says_what_is_missing(self):
        self.restart({"commit": KERNEL_COMMIT})

        def hangs(host, who):
            raise checks.CheckFailed("the NeXT did not run with its Workspace shown within 900 s")

        silent = testloop.NoAnswer("%s does not answer" % PI)
        with unittest.mock.patch.object(checks, "wait_for_workspace", hangs), \
                unittest.mock.patch.object(testloop, "system_state", side_effect=silent):
            returned, errors = self.failed_main(self.kernel(LOADED_KERNEL))
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertIn(checks.STATE_UNREADABLE_FORMAT % silent, errors)
        self.assertIn("the Pi's log since its start in", errors)
        self.assertEqual(len(self.kept_evidence()), 1)
        self.assertTrue(self.kept_evidence()[0].endswith(checks.LOG_FILE_FORMAT % ""))

    def test_a_shutdown_that_fails_keeps_the_log_brings_the_next_back_and_runs_no_check(self):
        def no_panel(host, who):
            self.calls.append("power_off")
            raise checks.CheckFailed("no Power panel after the power key within 900 s")

        with unittest.mock.patch.object(checks, "power_off", no_panel):
            returned, errors = self.failed_main(self.kernel(LOADED_KERNEL))
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(self.calls, ["power_off", "start_next"])
        for clause in ("did not shut down", "no Power panel", "the Pi's log since its start in", "started again",
                       "no check ran"):
            self.assertIn(clause, errors)

    def test_a_kernel_that_goes_on_is_waited_for_before_the_checks(self):
        self.restart({"commit": KERNEL_COMMIT})
        returned, checked, printed, _ = self.run_main(checks.KERNEL_OPTION, self.kernel(LOADED_KERNEL), "cores")
        self.assertEqual(returned, checks.EXIT_OK)
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "workspace", "quiet"])
        self.assertEqual(checked, [(PI, SESSION, "cores")])
        start, check = printed.splitlines()
        self.assertTrue(start.startswith("%s %s start 1/1: %s " % (PI, KERNEL_COMMIT, checks.STEP_SHUTDOWN)), start)
        self.assertEqual(self.step_names(start), [checks.STEP_SHUTDOWN, checks.STEP_UPLOAD, checks.STEP_RESTART,
                                                  checks.STEP_WORKSPACE, checks.STEP_QUIET])
        self.assertEqual(check, "%s %s cores: held" % (PI, KERNEL_COMMIT))

    def test_a_series_puts_the_kernel_on_once_and_restarts_into_it_for_every_other_start(self):
        self.restart({"commit": KERNEL_COMMIT})
        returned, checked, printed, _ = self.run_main(checks.KERNEL_OPTION, self.kernel(LOADED_KERNEL),
                                                      checks.STARTS_OPTION, "3", "cores")
        self.assertEqual(returned, checks.EXIT_OK)
        once = ["power_off", ("restart", KERNEL_COMMIT), "workspace", "quiet"]
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "workspace", "quiet"] + once + once)
        self.assertEqual(checked, [(PI, SESSION, "cores")] * 3)
        starts = [line for line in printed.splitlines() if " start " in line]
        self.assertEqual([line.split(":")[0] for line in starts],
                         ["%s %s start %d/3" % (PI, KERNEL_COMMIT, number) for number in (1, 2, 3)])
        self.assertNotIn(checks.STEP_UPLOAD, starts[1] + starts[2])

    def test_a_series_without_a_kernel_restarts_into_the_commit_the_pi_runs(self):
        self.restart({"commit": KERNEL_COMMIT})
        returned, checked, _, _ = self.run_main(checks.STARTS_OPTION, "2", "cores")
        self.assertEqual(returned, checks.EXIT_OK)
        self.assertEqual(self.calls, ["power_off", ("restart", KERNEL_COMMIT), "workspace", "quiet"] * 2)
        self.assertEqual(len(checked), 2)

    def test_a_series_of_checks_that_do_not_read_nextstep_begins_at_its_workspace(self):
        self.restart({"commit": KERNEL_COMMIT})
        returned, checked, printed, _ = self.run_main(checks.STARTS_OPTION, "2", "network", "restart")
        self.assertEqual(returned, checks.EXIT_OK)
        self.assertEqual(self.calls, ["power_off", ("restart", KERNEL_COMMIT), "workspace"] * 2)
        self.assertEqual(len(checked), 4)
        for start in (line for line in printed.splitlines() if " start " in line):
            self.assertEqual(self.step_names(start), [checks.STEP_SHUTDOWN, checks.STEP_RESTART, checks.STEP_WORKSPACE])

    def test_a_slow_upload_fails_the_series_after_the_line_of_its_start(self):
        self.restart({"commit": KERNEL_COMMIT})
        with unittest.mock.patch.object(checks, "upload_seconds_max", return_value=EVERY_UPLOAD_IS_SLOW):
            returned, checked, printed, errors = self.run_main(checks.KERNEL_OPTION, self.kernel(LOADED_KERNEL),
                                                               checks.STARTS_OPTION, "2", "cores")
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(checked, [])
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "workspace", "quiet"])
        self.assertIn(checks.STEP_UPLOAD, printed)
        self.assertIn("more than the %d s an upload of its size may take" % EVERY_UPLOAD_IS_SLOW, errors)
        self.assertIn("no check ran", errors)

    def test_the_upload_limit_grows_with_the_kernel_s_size_and_never_falls_below_its_floor(self):
        small, large = self.kernel(LOADED_KERNEL), self.kernel("large.img")
        with open(large, "ab") as large_file:
            large_file.truncate(LARGE_KERNEL_BYTES)
        self.assertEqual(checks.upload_seconds_max(small), checks.UPLOAD_SECONDS_MIN)
        self.assertEqual(checks.upload_seconds_max(large),
                         math.ceil(LARGE_KERNEL_BYTES / checks.UPLOAD_BYTES_PER_SECOND_MIN))

    def test_a_large_kernel_whose_upload_takes_longer_than_the_floor_is_not_a_failure(self):
        large = self.kernel(LOADED_KERNEL)
        with open(large, "ab") as large_file:
            large_file.truncate(LARGE_KERNEL_BYTES)
        checks.require_quick_upload(PI, large, [(checks.STEP_UPLOAD, LARGE_KERNEL_UPLOAD_SECONDS)])
        with self.assertRaises(checks.CheckFailed):
            checks.require_quick_upload(PI, large, [(checks.STEP_UPLOAD, checks.upload_seconds_max(large) + 1)])

    def step_names(self, line):
        """The names of the steps a start's LINE gives the seconds of, in their order."""
        return [part.split()[0] for part in line.split(": ", 1)[1].split(", ")]

    def test_a_series_stops_after_the_first_start_whose_checks_did_not_all_hold(self):
        self.restart({"commit": KERNEL_COMMIT})
        with unittest.mock.patch.object(testloop, "require_lease"), \
                unittest.mock.patch.object(checks, "run_check", side_effect=[(True, "held"), (False, "FAILED: no"),
                                                                             (True, "held")]) as checked, \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            returned = checks.main([PI, checks.STARTS_OPTION, "5", "cores", "menu", testloop.WHO_OPTION, SESSION])
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(checked.call_count, 2)
        self.assertEqual(self.calls.count("power_off"), 1)

    def test_a_restart_that_does_not_come_back_starts_the_next_again_and_stops_the_series(self):
        self.restart(testloop.TestLoopError("%s did not come back within 120 s" % PI))
        returned, checked, _, errors = self.run_main(checks.STARTS_OPTION, "4", "cores")
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(checked, [])
        self.assertEqual(self.calls, ["power_off", ("restart", KERNEL_COMMIT), "start_next"])
        self.assertIn("did not restart into %s" % KERNEL_COMMIT, errors)
        self.assertIn("the Pi's log since its start in", errors)
        self.assertIn("started again", errors)


class RecoveryTest(QuickWaits):
    """After a start that failed, the Pi's log since its start is kept in a file of a folder of its own, and the NeXT is
    brought back to its Workspace, with restart_next only where it does not show it. The logs go into the test's
    folder, and restart_next is played by a stand-in that STARTED lists the sessions of."""

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        self.started = []
        for module, name, value in ((tempfile, "tempdir", self.folder),
                                    (checks, "start_next",
                                     lambda host, who: self.started.append(who) or SWITCH_ON_SECONDS)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def test_a_next_that_shows_its_workspace_is_left_as_it_is(self):
        self.admin([WORKSPACE])
        self.assertEqual(checks.recovered(PI, SESSION), "the NeXT shows its Workspace")
        self.assertEqual(self.started, [])

    def test_a_next_anywhere_else_is_started_again(self):
        stopped_with_workspace = next_state(running=False, screen=testloop.WORKSPACE_SCREEN)
        for state in (next_state(), SWITCHED_OFF, POWER_PANEL, stopped_with_workspace):
            self.started.clear()
            self.admin([state])
            with self.subTest(state=state):
                self.assertEqual(checks.recovered(PI, SESSION),
                                 "the NeXT was started again and showed its Workspace after %d s" % SWITCH_ON_SECONDS)
                self.assertEqual(self.started, [SESSION])

    def test_a_next_that_does_not_come_back_says_why(self):
        self.admin([next_state()])
        failure = checks.CheckFailed("the NeXT did not run with its Workspace shown within 900 s")
        with unittest.mock.patch.object(checks, "start_next", side_effect=failure):
            clause = checks.recovered(PI, SESSION)
        self.assertEqual(clause, "the NeXT could not be brought back to its Workspace: %s" % failure)

    def kept_files(self):
        """The files saved_evidence() kept in the test's folder, by the end of their names: `-log.txt` and
        `-system-state.json`, each as its path, and the folder's name."""
        (kept,) = os.listdir(self.folder)
        self.assertTrue(kept.startswith(checks.FOLDER_PREFIX_FORMAT % "start"), kept)
        return kept, {name: os.path.join(self.folder, kept, name) for name in os.listdir(os.path.join(self.folder, kept))}

    def test_the_log_and_the_state_are_kept_in_files_the_clause_names(self):
        state = next_state()
        with unittest.mock.patch.object(testloop, "log_since_start", return_value=YIELD_LOG), \
                unittest.mock.patch.object(testloop, "system_state", return_value=state):
            clause = checks.saved_evidence(PI, "start")
        _, files = self.kept_files()
        (log_path,) = [path for name, path in files.items() if name.endswith(checks.LOG_FILE_FORMAT % "")]
        (state_path,) = [path for name, path in files.items() if name.endswith(checks.STATE_FILE_FORMAT % "")]
        for path in (log_path, state_path):
            self.assertRegex(os.path.basename(path), r"^%s-\d{8}T\d{6}Z-" % PI)
        self.assertEqual(clause, "its system state in %s and the Pi's log since its start in %s" % (state_path, log_path))
        with open(log_path, encoding="utf-8") as log_file:
            self.assertEqual(log_file.read(), YIELD_LOG)
        with open(state_path, encoding="utf-8") as state_file:
            self.assertEqual(json.load(state_file), state)

    def test_a_log_that_cannot_be_read_says_why_and_the_state_is_still_kept(self):
        unreadable = testloop.TestLoopError(LOG_UNREADABLE)
        with unittest.mock.patch.object(testloop, "log_since_start", side_effect=unreadable), \
                unittest.mock.patch.object(testloop, "system_state", return_value=next_state()):
            clause = checks.saved_evidence(PI, "start")
        _, files = self.kept_files()
        self.assertEqual(len(files), 1)
        self.assertTrue(clause.endswith(" and " + checks.LOG_UNREADABLE_FORMAT % LOG_UNREADABLE), clause)

    def test_a_state_that_cannot_be_read_says_why_and_the_log_is_still_kept(self):
        unreadable = testloop.NoAnswer("%s does not answer" % PI)
        with unittest.mock.patch.object(testloop, "log_since_start", return_value=YIELD_LOG), \
                unittest.mock.patch.object(testloop, "system_state", side_effect=unreadable):
            clause = checks.saved_evidence(PI, "start")
        _, files = self.kept_files()
        self.assertEqual(len(files), 1)
        self.assertTrue(clause.endswith(" and " + checks.STATE_UNREADABLE_FORMAT % unreadable), clause)

    def test_nothing_that_can_be_read_leaves_no_folder(self):
        unreadable = testloop.TestLoopError(LOG_UNREADABLE)
        with unittest.mock.patch.object(testloop, "log_since_start", side_effect=unreadable), \
                unittest.mock.patch.object(testloop, "system_state", side_effect=unreadable):
            clause = checks.saved_evidence(PI, "start")
        self.assertEqual(clause, "%s and %s" % (checks.STATE_UNREADABLE_FORMAT % LOG_UNREADABLE,
                                                 checks.LOG_UNREADABLE_FORMAT % LOG_UNREADABLE))
        self.assertEqual(os.listdir(self.folder), [])


# The lease LeaseTest holds, in pilock.py's minutes: `0.01`, 0.6 s. How long before its end pilock.py run would stop
# the command, in seconds: `0.1`. How often the wait extends it, in seconds: `0.05`. How long the waits for the
# Workspace and the Power panel last, in seconds: `1.5`, more than twice the lease.
LEASE_TEST_MINUTES = 0.01
LEASE_TEST_GRACE_SECONDS = 0.1
LEASE_TEST_EVERY_SECONDS = 0.05
LEASE_TEST_WAIT_SECONDS = 1.5


class LeaseTest(unittest.TestCase):
    """A wait on the stream of state events keeps the lease that tests/pi/pilock.py run holds for the command, so a wait
    longer than the lease ends with its result before pilock.py run stops the command (pilock.seconds_until_stop()).
    The lease is a real one of pilock.py in the test's folder, and it, the time before its end at which pilock.py run
    stops the command, and the waits are shortened in proportion (LEASE_TEST_MINUTES). STOPS lists the seconds
    pilock.py run would still let the command run, just before each extension and at the end of each opening of the
    stream; as the lease only shrinks between them, the least of them is the least it ever had."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        for module, name, value in ((pilock, "LOCK_ROOT", folder.name),
                                    (pilock, "MAX_LEASE_MINUTES", LEASE_TEST_MINUTES),
                                    (pilock, "STOP_GRACE_SECONDS", LEASE_TEST_GRACE_SECONDS),
                                    (checks, "LEASE_EXTEND_EVERY_SECONDS", LEASE_TEST_EVERY_SECONDS),
                                    (checks, "START_WAIT_SECONDS", LEASE_TEST_WAIT_SECONDS),
                                    (checks, "PANEL_WAIT_SECONDS", LEASE_TEST_WAIT_SECONDS)):
            self.patch(module, name, value)
        _, token = pilock.try_acquire_lease(folder.name, SESSION, PI, LEASE_TEST_MINUTES)
        environment = unittest.mock.patch.dict(os.environ, {pilock.TOKEN_VARIABLE: token})
        environment.start()
        self.addCleanup(environment.stop)
        self.stops = []

        def look():
            """Adds to STOPS what is left until pilock.py run would stop the command."""
            self.stops.append(pilock.seconds_until_stop(folder.name, PI, SESSION, token))

        extend = checks.extend_lease

        def look_and_extend(host, who):
            """checks.extend_lease(), after a look at what is left of the lease."""
            look()
            extend(host, who)

        self.stream = StandInStream([([next_state()], STREAM_HOLDS)], until_deadline=True)
        wait = events.wait_for_state

        def wait_and_look(host, condition, seconds):
            """events.wait_for_state() on the stand-in stream, and a look at what is left of the lease at its end."""
            try:
                return wait(host, condition, seconds, self.stream)
            finally:
                look()

        self.patch(checks, "extend_lease", look_and_extend)
        self.patch(events, "wait_for_state", wait_and_look)

    def patch(self, module, name, value):
        """Gives MODULE's NAME the VALUE for the rest of the test."""
        patched = unittest.mock.patch.object(module, name, value)
        patched.start()
        self.addCleanup(patched.stop)

    def test_a_start_that_hangs_for_the_whole_wait_fails_before_pilock_stops_the_command(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIn("did not run with its Workspace shown within", str(raised.exception))
        self.assertEqual(self.stream.opened, 1)
        self.assertGreater(min(self.stops), 0)
        self.assertGreater(len(self.stops), 2)

    def test_a_shutdown_whose_power_panel_never_comes_fails_before_pilock_stops_the_command(self):
        with unittest.mock.patch.object(testloop, "system_state", return_value=WORKSPACE), \
                unittest.mock.patch.object(testloop, "key"), self.assertRaises(checks.CheckFailed) as raised:
            checks.power_off(PI, SESSION)
        self.assertIn("no Power panel after the power key within", str(raised.exception))
        self.assertGreater(min(self.stops), 0)
        self.assertGreater(len(self.stops), 2)

    def test_a_lease_lost_during_the_wait_ends_the_command_once_the_wait_ends(self):
        lost = testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease is gone")
        extensions = iter([None])

        def extend_once(host, who):
            """Extends the lease the first time and finds it gone after."""
            if next(extensions, lost) is lost:
                raise lost

        with unittest.mock.patch.object(checks, "extend_lease", extend_once), \
                self.assertRaises(testloop.NoLease) as raised:
            checks.wait_for_workspace(PI, SESSION)
        self.assertIs(raised.exception, lost)


class TitleBarTest(unittest.TestCase):
    """The File Viewer's title bar and its height are found on the screen."""

    def test_the_file_viewer_is_found_on_a_recorded_screen(self):
        ppm = recording(FILE_VIEWER)
        bar = checks.title_bar(ppm)
        self.assertEqual(bar, FILE_VIEWER_BAR)
        self.assertEqual(checks.window_height(ppm, bar[0], bar[1]), FILE_VIEWER_HEIGHT)

    def test_the_file_viewer_is_found_where_another_recording_has_it(self):
        self.assertEqual(checks.title_bar(recording(WORKSPACE_RECORDING)), WORKSPACE_FIRST_BAR)

    def test_a_menu_alone_has_no_title_bar(self):
        ppm = paint(picture(), 0, 0, MENU_WIDTH, MENU_TITLE_ROWS, checks.BLACK)
        self.assertIsNone(checks.title_bar(bytes(ppm)))

    def test_a_shorter_run_and_one_right_of_the_dock_are_no_title_bar(self):
        ppm = picture()
        paint(ppm, 10, 5, 10 + checks.TITLE_BAR_MIN - 1, 6, checks.BLACK)
        paint(ppm, checks.DOCK_LEFT - 10, 7, WIDTH, 8, checks.BLACK)
        paint(ppm, 100, 50, 500, 51, checks.BLACK)
        paint(ppm, 100, 50, 101, 150, checks.BLACK)
        self.assertEqual(checks.title_bar(bytes(ppm)), (100, 50, 400))
        self.assertEqual(checks.window_height(bytes(ppm), 100, 50), 100)

    def test_a_run_of_zero_bytes_that_begins_inside_a_pixel_is_taken_from_its_first_whole_pixel(self):
        ppm = picture()
        paint(ppm, 99, 20, 100, 21, b"\x10\x00\x00")
        paint(ppm, 100, 20, 450, 21, checks.BLACK)
        self.assertEqual(checks.title_bar(bytes(ppm)), (100, 20, 350))


def panel_picture(frame, width=MENU_PICTURE_WIDTH, height=MENU_PICTURE_HEIGHT):
    """The menu's picture, WIDTH by HEIGHT pixels, with the menu's title bar in its top left corner and a panel's black
    frame line at FRAME, (left, top, right, bottom), as DrawFrameLine() draws it."""
    ppm = paint(picture(width, height), 0, 0, MENU_WIDTH, MENU_TITLE_ROWS, checks.BLACK)
    left, top, right, bottom = frame
    for box in ((left, top, right, top + 1), (left, bottom - 1, right, bottom), (left, top, left + 1, bottom),
                (right - 1, top, right, bottom)):
        paint(ppm, *box, checks.BLACK)
    return bytes(ppm)


# How far the info-lamps tests move the Info panel from where the layout has it, (across, down), as a panel left
# elsewhere stands.
INFO_MOVED = (20, 10)
# A lit lamp's color, the darker green (`--lamp-live-start`), and a dark one's (`--lamp-dark`), as previously-admin/design/kit/leds.css has
# them.
LIT_LAMP = bytes((0x16, 0x78, 0x2B))
DARK_LAMP = bytes((0x26, 0x26, 0x26))
# The lamps the info-lamps tests light: Core 0's first seven, a share of 35 %, and two of the chart's newest column.
CORE_LIT = 7
CORE_SHARE = 35.0
COLUMN_LIT = 2


def info_picture(core_lit=CORE_LIT, column_lit=COLUMN_LIT, moved=INFO_MOVED):
    """The menu's picture with the Info panel's frame line where the layout has it, moved by MOVED, every lamp of its
    rows and its chart dark but Core 0's first CORE_LIT and the chart's newest column's lowest COLUMN_LIT, each lamp
    painted over the box the kernel puts it on."""
    frame, rows, chart = checks.info_lamp_parts()
    left, top = round(frame[0]) + moved[0], round(frame[1]) + moved[1]
    ppm = bytearray(panel_picture((left, top, left + round(frame[2]), top + round(frame[3]))))
    lamps = checks.chart_lamps()
    lit = set(map(tuple, rows[0][:core_lit])) | set(map(tuple, chart[len(chart) - lamps:len(chart) - lamps + column_lit]))
    for box in [box for row in rows for box in row] + chart:
        colour = LIT_LAMP if tuple(box) in lit else DARK_LAMP
        paint(ppm, moved[0] + round(box[0]), moved[1] + round(box[1]), moved[0] + round(box[0] + box[2]),
              moved[1] + round(box[1] + box[3]), colour)
    return bytes(ppm)


class InfoLampsTest(unittest.TestCase):
    """The info-lamps check finds the Info panel's lamps where the measured layout has them, counts those lit, and
    holds them against the activity stream's cores."""

    def test_the_layout_has_a_row_for_each_core_and_the_load_chart(self):
        _, rows, chart = checks.info_lamp_parts()
        self.assertEqual([len(row) for row in rows], [20, 20, 20, 20])
        self.assertEqual(checks.chart_lamps(), 9)
        self.assertEqual(len(chart), 36 * 9)

    def test_the_lit_lamps_are_counted_where_the_panel_stands(self):
        frame, rows, chart = checks.info_lamp_parts()
        ppm = info_picture()
        offset = checks.info_offset(ppm, frame)
        self.assertEqual(offset, INFO_MOVED)
        self.assertEqual(checks.lit_rows(ppm, rows, offset), [CORE_LIT, 0, 0, 0])
        columns = checks.lit_columns(ppm, chart, checks.chart_lamps(), offset)
        self.assertEqual((columns[-1], sum(columns[:-1])), (COLUMN_LIT, 0))

    def run_check(self, pictures, loads):
        """check_info_lamps() on PI with the menu's keys and waits left out, PICTURES the screenshots it takes and
        LOADS the cores' load it reads."""
        with unittest.mock.patch.object(checks, "require_nextstep_without_menu"), \
                unittest.mock.patch.object(checks, "open_menu_alone"), \
                unittest.mock.patch.object(checks, "press_keys"), \
                unittest.mock.patch.object(checks, "close_menu"), \
                unittest.mock.patch.object(checks, "INFO_PICTURES_APART_SECONDS", 0), \
                unittest.mock.patch.object(testloop, "status", return_value={"model": PI_MODEL}), \
                unittest.mock.patch.object(checks, "read_cores", return_value=loads), \
                unittest.mock.patch.object(testloop, "screenshot", side_effect=pictures):
            return checks.check_info_lamps(PI)

    def test_lamps_that_follow_the_stream_and_change_hold(self):
        text = self.run_check([info_picture(), info_picture(column_lit=COLUMN_LIT + 1)], [CORE_SHARE, 0.0, 0.0, 0.0])
        self.assertTrue(text.startswith("cores lit 7 0 0 0 of 20, the stream's 35.0 0.0 0.0 0.0; load columns "), text)

    def test_a_row_off_the_stream_fails(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check([info_picture(), info_picture(column_lit=1)], [100.0, 0.0, 0.0, 0.0])
        self.assertIn("core 0 off the stream's share", str(raised.exception))

    def test_a_dark_newest_column_fails(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check([info_picture(), info_picture(column_lit=0)], [CORE_SHARE, 0.0, 0.0, 0.0])
        self.assertIn("newest column is dark", str(raised.exception))

    def test_a_panel_that_does_not_change_fails(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.run_check([info_picture(), info_picture()], [CORE_SHARE, 0.0, 0.0, 0.0])
        self.assertIn("did not change", str(raised.exception))


class PanelPlaceTest(unittest.TestCase):
    """The panel-place check finds the Cockpit's panel in its picture, and reads and writes the place it is saved
    at."""

    # The Startup panel where the menu lays it out, as (left, top, right, bottom).
    STARTUP = (126, 8, 754, 322)

    def test_the_panel_is_found_beside_the_menu(self):
        self.assertEqual(checks.panel_frame(panel_picture(self.STARTUP)), self.STARTUP)

    def test_a_panel_right_of_the_docks_column_is_found_in_a_wide_picture(self):
        frame = (480, 300, 1108, 614)
        self.assertEqual(checks.panel_frame(panel_picture(frame, WIDTH, HEIGHT)), frame)

    def test_the_menu_alone_has_no_panel(self):
        self.assertIsNone(checks.panel_frame(bytes(paint(picture(MENU_PICTURE_WIDTH, MENU_PICTURE_HEIGHT), 0, 0,
                                                         MENU_WIDTH, MENU_TITLE_ROWS, checks.BLACK))))

    def test_the_place_is_the_frames_top_left_corner_as_the_settings_file_holds_it(self):
        self.assertEqual(checks.place_text(self.STARTUP), "126,8")
        self.assertEqual(checks.stored_place(b"volume=90\npanel_startup_at = 166,68\n"), "166,68")
        self.assertIsNone(checks.stored_place(b"volume=90\npanel_info_at=1,2\n"))

    def test_a_frame_moves_by_its_shift(self):
        self.assertEqual(checks.shifted_frame(self.STARTUP, (40, -8)), (166, 0, 794, 314))


class PointerTest(unittest.TestCase):
    """The pointer's target, its box, and the drag's direction towards the middle of the screen."""

    def test_the_pointer_grabs_the_bar_a_third_along_in_its_middle(self):
        self.assertEqual(checks.pointer_target(FILE_VIEWER_BAR), (178 + 604 // 3, 213 + checks.POINTER_DROP))

    def test_the_pointer_is_near_within_its_slack(self):
        self.assertTrue(checks.near((340, 225), (379, 221)))
        self.assertFalse(checks.near((379, 228), (379, 221)))

    def test_the_drag_goes_towards_the_middle(self):
        size = (WIDTH, HEIGHT)
        across, down = checks.DRAG_DISTANCE
        self.assertEqual(checks.drag_direction((10, 10, 600), size), (across, down))
        self.assertEqual(checks.drag_direction((500, 10, 600), size), (-across, down))
        self.assertEqual(checks.drag_direction((10, 600, 600), size), (across, -down))

    def test_the_ratio_is_the_pixels_a_unit_moved_the_window_and_falls_back_where_none_is_measured(self):
        self.assertEqual(checks.pixels_per_unit((86, 37), (150, 70)), (86 / 150, 37 / 70))
        fallback = checks.FIRST_POINTER_SCALE
        self.assertEqual(checks.pixels_per_unit((0, 37), (150, 70)), (fallback, 37 / 70))
        self.assertEqual(checks.pixels_per_unit((86, -3), (150, 70)), (86 / 150, fallback))
        self.assertEqual(checks.pixels_per_unit((86, 37), (150, 0)), (86 / 150, fallback))

    def test_the_way_back_is_the_remaining_pixels_over_the_ratio_rounded_away_from_zero(self):
        cases = (
            ((0, 0), (0.57, 0.57), (0, 0)),
            ((0, 3), (0.57, 0.57), (0, 6)),
            ((0, -3), (0.57, 0.57), (0, -6)),
            ((5, 0), (0.83, 0.57), (7, 0)),
            ((-5, 0), (0.83, 0.57), (-7, 0)),
            ((4, -4), (0.5, 0.5), (8, -8)),
        )
        for remaining, ratios, expected in cases:
            with self.subTest(remaining=remaining, ratios=ratios):
                self.assertEqual(checks.return_units(remaining, ratios), expected)

    def test_a_pixel_still_to_go_is_never_given_zero_units(self):
        for ratio in (0.57, 0.83, 1.0, 2.5):
            with self.subTest(ratio=ratio):
                self.assertEqual(checks.return_units((1, -1), (ratio, ratio)), (math.ceil(1 / ratio), -math.ceil(1 / ratio)))
                self.assertNotEqual(checks.return_units((1, 0), (ratio, ratio))[0], 0)
                self.assertNotEqual(checks.return_units((0, -1), (ratio, ratio))[1], 0)

    # What ImageMagick 7.1.2 lists for a difference on next5 in which the pointer moved and the Finder's text
    # field's cursor blinked.
    OBJECTS = ("Objects (id: bounding-box centroid area mean-color):\n"
               "  0: 1040x832+0+0 519.5,415.5 865171 gray(0)\n"
               "  1: 11x16+431+27 434.6,34.6 94 gray(255)\n"
               "  2: 1x15+238+303 238.0,310.0 15 gray(255)\n")

    def test_the_changed_parts_are_read_and_the_black_one_left_out(self):
        self.assertEqual(checks.changed_parts(self.OBJECTS), [(431, 27, 442, 43, 94), (238, 303, 239, 318, 15)])

    def test_black_in_any_notation_is_the_background(self):
        for color in ("gray(0)", "srgb(0,0,0)", "black", "#000000"):
            self.assertTrue(checks.is_background(color), color)
        for color in ("gray(255)", "srgb(255,255,255)", "white", "gray(0.5)"):
            self.assertFalse(checks.is_background(color), color)

    def test_the_pointer_is_the_largest_part_with_its_neighbors_and_not_a_cursor_further_off(self):
        cursor = (238, 303, 239, 318, 15)
        arrow_tip = (431, 27, 436, 33, 20)
        arrow_rest = (433, 30, 442, 43, 50)
        self.assertEqual(checks.pointer_tip([cursor, arrow_rest, arrow_tip]), (431, 27))
        self.assertEqual(checks.pointer_tip(checks.changed_parts(self.OBJECTS)), (431, 27))
        self.assertIsNone(checks.pointer_tip([]))

    def test_a_screenshot_is_compared_left_of_the_dock_and_the_menus_picture_whole(self):
        self.assertEqual(screens.picture(checks.screen_only(bytes(picture())))[:2], (checks.DOCK_LEFT, HEIGHT))
        menu = bytes(paint(picture(MENU_PICTURE_WIDTH, MENU_PICTURE_HEIGHT), MENU_PICTURE_WIDTH - 1,
                           MENU_PICTURE_HEIGHT - 1, MENU_PICTURE_WIDTH, MENU_PICTURE_HEIGHT, WHITE))
        self.assertEqual(checks.screen_only(menu), menu)

    def test_a_crop_keeps_its_pixels(self):
        ppm = paint(picture(), 3, 4, 5, 6, WHITE)
        cropped = checks.crop(bytes(ppm), (3, 4, 6, 7))
        self.assertEqual(screens.picture(cropped), (3, 3, WHITE * 2 + BACKGROUND + WHITE * 2 + BACKGROUND + BACKGROUND * 3))


# The displays of next5 with its NeXTdimension running as NeXTSTEP arranges them, as (left, top, right, bottom) with
# right and bottom excluded, in pixels: the cube's own display, and below it the NeXTdimension's, whose left edge
# stands under the cube's column 576 (2026-12-06).
CUBE_DISPLAY = (0, 0, WIDTH, HEIGHT)
DIMENSION_DISPLAY = (576, HEIGHT, 576 + WIDTH, 2 * HEIGHT)


class WorkspaceHomeTest(unittest.TestCase):
    """home_on_workspace() takes the pointer into the top left corner of the display testloop.screenshot() shows,
    with a NeXTdimension running and without one, and a move from there that goes too far stays on that display.
    NeXTSTEP is played by a stand-in that moves the pointer a pixel a mouse unit and keeps it on its displays: a move
    that would end on none of them stops at the edge of the display the pointer was on, as next5 showed (2026-12-06)."""

    @staticmethod
    def kept_on(displays, before, point):
        """POINT, (x, y), where it lies on one of DISPLAYS, else the point of the display holding BEFORE, (x, y), that
        is nearest to it."""
        def holds(display, spot):
            return display[0] <= spot[0] < display[2] and display[1] <= spot[1] < display[3]

        if any(holds(display, point) for display in displays):
            return point
        left, top, right, bottom = next(display for display in displays if holds(display, before))
        return min(max(point[0], left), right - 1), min(max(point[1], top), bottom - 1)

    def pointer_after(self, displays, start, *moves):
        """Where the pointer ends on DISPLAYS from START, (x, y), after home_on_workspace() and then move() by each of
        MOVES, (dx, dy)."""
        pointer = [start]

        def mouse(host, dx, dy, buttons):
            pointer[0] = self.kept_on(displays, pointer[0], (pointer[0][0] + dx, pointer[0][1] + dy))

        with unittest.mock.patch.object(testloop, "mouse", mouse), \
                unittest.mock.patch.object(checks.time, "sleep"):
            checks.home_on_workspace(PI)
            for dx, dy in moves:
                checks.move(PI, dx, dy, step=checks.HOME_STEP)
        return pointer[0]

    def test_with_a_nextdimension_the_pointer_comes_to_its_top_left_corner_from_anywhere(self):
        displays = (CUBE_DISPLAY, DIMENSION_DISPLAY)
        for start in ((0, 0), (WIDTH - 1, 0), (0, HEIGHT - 1), (WIDTH - 1, HEIGHT - 1), (1000, 1000),
                      (DIMENSION_DISPLAY[2] - 1, DIMENSION_DISPLAY[3] - 1)):
            with self.subTest(start=start):
                self.assertEqual(self.pointer_after(displays, start), DIMENSION_DISPLAY[:2])

    def test_on_one_display_the_pointer_comes_to_its_top_left_corner(self):
        for start in ((0, 0), (WIDTH - 1, 0), (500, 400), (WIDTH - 1, HEIGHT - 1)):
            with self.subTest(start=start):
                self.assertEqual(self.pointer_after((CUBE_DISPLAY,), start), (0, 0))

    def test_a_move_from_home_that_goes_too_far_stays_on_the_nextdimensions_display(self):
        displays = (CUBE_DISPLAY, DIMENSION_DISPLAY)
        too_far = (2 * WIDTH, 2 * HEIGHT)
        self.assertEqual(self.pointer_after(displays, (0, 0), (too_far[0], 0)),
                         (DIMENSION_DISPLAY[2] - 1, DIMENSION_DISPLAY[1]))
        self.assertEqual(self.pointer_after(displays, (0, 0), (0, too_far[1])),
                         (DIMENSION_DISPLAY[0], DIMENSION_DISPLAY[3] - 1))


# The pace PaceTest spaces its requests at, in seconds: `0.1`, the load check's (checks.LOAD_PACE_SECONDS). The time a
# quick answer takes, and a slow one's, which is longer than two periods: `0.02` and `0.25`.
PACE_PERIOD = 0.1
QUICK_ANSWER = 0.02
SLOW_ANSWER = 0.25


class PaceTest(unittest.TestCase):
    """The load check's requests go a period apart from the first, the ones after a slow answer make up for it, and
    move() calls its pause after each request. The clock is a stand-in that only the answers and the pace's waits move
    on, so the times are exact."""

    def setUp(self):
        self.now = 0.0
        self.sent = []
        self.pace = checks.Pace(PACE_PERIOD, clock=lambda: self.now, sleep=self.sleep)

    def sleep(self, seconds):
        """The stand-in for time.sleep(): moves the clock on by SECONDS."""
        self.now += seconds

    def request(self, answer):
        """A request sent now that takes ANSWER seconds to be answered, followed by the pace."""
        self.sent.append(round(self.now, 6))
        self.now += answer
        self.pace()

    def test_quick_answers_are_spaced_a_period_apart(self):
        for _ in range(4):
            self.request(QUICK_ANSWER)
        self.assertEqual(self.sent, [0.0, 0.1, 0.2, 0.3])
        self.assertAlmostEqual(self.pace.rate(), 1 / PACE_PERIOD)

    def test_the_requests_after_a_slow_answer_make_up_for_it(self):
        for answer in (QUICK_ANSWER, SLOW_ANSWER, QUICK_ANSWER, QUICK_ANSWER, QUICK_ANSWER):
            self.request(answer)
        # The slow answer ends at 0.35, after the third request's time of 0.2 and the fourth's of 0.3, so both go at
        # once, and the fifth keeps its own time of 0.4.
        self.assertEqual(self.sent, [0.0, 0.1, 0.35, 0.37, 0.4])
        self.assertAlmostEqual(self.pace.rate(), 1 / PACE_PERIOD)

    def test_answers_slower_than_the_pace_lower_its_rate(self):
        for _ in range(4):
            self.request(SLOW_ANSWER)
        self.assertAlmostEqual(self.pace.rate(), 1 / SLOW_ANSWER)
        self.assertEqual(self.pace.requests, 4)

    def test_a_pace_with_no_time_passed_has_no_rate(self):
        self.assertEqual(self.pace.rate(), 0)

    def test_move_calls_its_pause_after_each_request(self):
        requests = []
        with unittest.mock.patch.object(testloop, "mouse", lambda host, dx, dy, buttons: requests.append((dx, dy))):
            checks.move(PI, 5, -3, checks.LEFT_BUTTON, pause=self.pace)
        self.assertEqual(requests, [(2, -2), (2, -1), (1, 0)])
        self.assertEqual(self.pace.requests, len(requests))


class BringBackTest(unittest.TestCase):
    """The File Viewer is dragged on after the way back until its title bar is where it was, at most BRING_BACK_TRIES
    times, with the screen and the mouse played by stand-ins."""

    ORIGINAL = (137, 87, 604)
    RATIOS = (0.57, 0.57)
    # Where the title bar was before the way back, after the drag.
    MOVED = (223, 124)

    def bring(self, bars, looks=None):
        """What bring_back() returns, and the drags it made, where each settled screenshot shows the next of BARS.
        LOOKS, a list, gets what each settled screenshot was to wait for the bar to leave."""
        drags = []
        looks = [] if looks is None else looks
        with unittest.mock.patch.object(checks, "settled_screenshot",
                                        lambda host, folder, away_from=None: looks.append(away_from) or b"screen"), \
                unittest.mock.patch.object(checks, "title_bar", side_effect=list(bars)), \
                unittest.mock.patch.object(checks, "drag", lambda host, dx, dy: drags.append((dx, dy))):
            return checks.bring_back(PI, "folder", self.ORIGINAL, self.RATIOS, self.MOVED), drags

    def test_only_the_look_after_the_way_back_waits_for_the_bar_to_leave(self):
        # A drag on by a pixel or two may move the window by none, so the looks after it wait for no move.
        looks = []
        self.bring([(137, 90, 604), (137, 88, 604), self.ORIGINAL], looks)
        self.assertEqual(looks, [self.MOVED, None, None])

    def test_a_window_that_came_back_exactly_is_not_dragged_on(self):
        self.assertEqual(self.bring([self.ORIGINAL]), ((137, 87), []))

    def test_a_window_that_is_off_is_dragged_by_the_pixels_it_is_off_until_it_is_back(self):
        low = (137, 90, 604)
        self.assertEqual(self.bring([low, (137, 88, 604), self.ORIGINAL]),
                         ((137, 87), [checks.return_units((0, -3), self.RATIOS), checks.return_units((0, -1), self.RATIOS)]))

    def test_a_window_that_stays_off_is_dragged_on_only_so_often_as_allowed_and_reports_where_it_is(self):
        off = (138, 87, 604)
        position, drags = self.bring([off] * (checks.BRING_BACK_TRIES + 1))
        self.assertEqual(position, (138, 87))
        self.assertEqual(drags, [checks.return_units((-1, 0), self.RATIOS)] * checks.BRING_BACK_TRIES)

    def test_a_title_bar_that_is_gone_after_the_way_back_fails(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.bring([None])
        self.assertIn("gone after the way back", str(raised.exception))
        with self.assertRaises(checks.CheckFailed):
            self.bring([(137, 90, 604), None])


class SettledScreenshotTest(unittest.TestCase):
    """The screen counts as drawn at the first of two screenshots in a row that agree, taken one after the other from
    the start, and after a drag only once the title bar has left where it was. The screenshots and their comparison
    are played by stand-ins: each picture is its name, and two pictures agree where their names do."""

    # The title bar in the pictures before and after a drag, as title_bar() finds it.
    BARS = {b"before": (10, 20, 604), b"after": (50, 60, 604)}

    def settle(self, pictures, away_from=None):
        """What settled_screenshot() returns where the screenshots are PICTURES, an iterable, and how many it took."""
        shots = unittest.mock.Mock(side_effect=pictures)
        with unittest.mock.patch.object(testloop, "screenshot", shots), \
                unittest.mock.patch.object(checks, "SETTLE_WAIT_SECONDS", QUICK_SECONDS), \
                unittest.mock.patch.object(checks, "title_bar", self.BARS.get), \
                unittest.mock.patch.object(checks, "screen_only", lambda ppm: ppm), \
                unittest.mock.patch.object(checks, "differences",
                                           lambda first, second, folder, masks=(): (0, None) if first == second
                                           else (1, (0, 0, 1, 1))):
            return checks.settled_screenshot(PI, "folder", away_from), shots.call_count

    def test_the_first_of_two_that_agree_is_the_screen_from_the_first_screenshot_on(self):
        started = time.monotonic()
        self.assertEqual(self.settle([b"drawing", b"after", b"after"]), (b"after", 3))
        self.assertLess(time.monotonic() - started, QUICK_SECONDS)

    def test_after_a_drag_two_pictures_from_before_it_do_not_count(self):
        before = self.BARS[b"before"][:2]
        self.assertEqual(self.settle([b"before", b"before", b"after", b"after"], before), (b"after", 4))

    def test_a_bar_that_does_not_leave_fails_at_the_deadline(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.settle(itertools.repeat(b"before"), self.BARS[b"before"][:2])
        self.assertIn("did not move from 10,20", str(raised.exception))

    def test_a_screen_that_keeps_changing_fails_at_the_deadline(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.settle(itertools.cycle([b"drawing", b"after"]))
        self.assertIn("kept changing", str(raised.exception))


@unittest.skipUnless(shutil.which("magick"), "ImageMagick's magick is not on the PATH")
class DifferencesTest(unittest.TestCase):
    """ImageMagick counts the pixels in which two pictures differ, and finds the pointer that moved."""

    def setUp(self):
        self.folder = tempfile.mkdtemp(prefix="checks-test-")
        self.addCleanup(shutil.rmtree, self.folder)

    def test_equal_pictures_differ_nowhere(self):
        ppm = bytes(picture(64, 32))
        self.assertEqual(checks.differences(ppm, ppm, self.folder), (0, None))

    def test_one_channel_off_by_one_is_one_pixel(self):
        first = picture(64, 32, b"\x00\x00\x00")
        second = paint(picture(64, 32, b"\x00\x00\x00"), 7, 9, 8, 10, b"\x01\x00\x00")
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder), (1, (7, 9, 8, 10)))

    def test_pixels_apart_are_counted_and_boxed_together(self):
        first = picture(64, 32)
        second = paint(paint(picture(64, 32), 2, 3, 4, 4, WHITE), 40, 20, 41, 22, WHITE)
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder), (4, (2, 3, 41, 22)))

    def test_a_mask_leaves_its_box_out(self):
        first = picture(64, 32)
        second = paint(paint(picture(64, 32), 2, 3, 4, 4, WHITE), 40, 20, 41, 22, WHITE)
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder, [(0, 0, 10, 10)]), (2, (40, 20, 41, 22)))

    def test_the_pointer_is_found_where_it_moved_to(self):
        before = paint(picture(), 0, 0, 12, 18, WHITE)
        after = paint(picture(), 300, 200, 312, 218, WHITE)
        self.assertEqual(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder), (300, 200))
        self.assertIsNone(checks.pointer_moved(bytes(before), bytes(before), (0, 0), self.folder))

    def test_a_cursor_blinking_elsewhere_does_not_move_the_pointer(self):
        before = paint(picture(), 0, 0, 12, 18, WHITE)
        after = paint(paint(picture(), 300, 200, 312, 218, WHITE), 100, 600, 101, 615, WHITE)
        self.assertEqual(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder), (300, 200))

    def test_the_dock_is_left_out(self):
        before = picture()
        after = paint(picture(), checks.DOCK_LEFT + 20, 100, checks.DOCK_LEFT + 30, 110, WHITE)
        self.assertIsNone(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder))

    def test_a_pointer_that_moves_by_little_over_a_black_bar_is_found_by_comparing_with_the_screen_at_home(self):
        # The bar's title bar is (BAR_LEFT, BAR_TOP, BAR_WIDTH), so the pointer is aimed at (233, 48). The first move
        # lands the arrow up and to the left of that by ARROW_OFF_ACROSS, ARROW_OFF_DOWN, and the correction moves it
        # to the target, which is wholly inside the box left out around its old tip: only its white outline differs
        # from the black bar, and from the first move's screenshot nothing differs outside that box.
        bar = paint(picture(), BAR_LEFT, BAR_TOP, BAR_LEFT + BAR_WIDTH, BAR_TOP + BAR_ROWS, checks.BLACK)
        target = checks.pointer_target((BAR_LEFT, BAR_TOP, BAR_WIDTH))
        landed = (target[0] - ARROW_OFF_ACROSS, target[1] - ARROW_OFF_DOWN)
        first = arrow(bar, landed)
        second = arrow(bar, target)
        self.assertEqual(checks.differences(checks.screen_only(bytes(first)), checks.screen_only(bytes(second)),
                                            self.folder, [checks.pointer_box(landed)])[0], 0)
        with unittest.mock.patch.object(testloop, "screenshot", side_effect=[bytes(bar), bytes(first), bytes(second)]), \
                unittest.mock.patch.object(checks, "move"):
            returned, found_bar, tip = checks.grab_title_bar(PI, self.folder)
        self.assertEqual((returned, found_bar, tip), (bytes(second), (BAR_LEFT, BAR_TOP, BAR_WIDTH), target))

    def test_the_pointer_comes_to_its_target_and_gives_the_pixels_a_unit_moved_it(self):
        target = (300, 200)
        landed = (250, 150)
        home = picture()
        moves = []
        with unittest.mock.patch.object(testloop, "screenshot",
                                        side_effect=[bytes(arrow(home, landed)), bytes(arrow(home, target))]), \
                unittest.mock.patch.object(checks, "move", lambda host, dx, dy: moves.append((dx, dy))):
            _, tip, scale = checks.pointer_to(PI, bytes(home), target, self.folder)
        # Each move measures the pixels a unit moved the pointer again, and the last measure is the one returned.
        first = tuple(round(axis / checks.FIRST_POINTER_SCALE) for axis in target)
        first_scale = (landed[0] / first[0], landed[1] / first[1])
        second = tuple(round((target[axis] - landed[axis]) / first_scale[axis]) for axis in (0, 1))
        self.assertEqual(tip, target)
        self.assertEqual(moves, [first, second])
        self.assertEqual(scale, tuple((target[axis] - landed[axis]) / second[axis] for axis in (0, 1)))

    def test_a_pointer_that_does_not_get_there_fails(self):
        home = picture()
        landed = bytes(arrow(home, (250, 150)))
        with unittest.mock.patch.object(testloop, "screenshot", return_value=landed), \
                unittest.mock.patch.object(checks, "move"), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.pointer_to(PI, bytes(home), (600, 400), self.folder)
        self.assertIn("not to (600, 400)", str(raised.exception))


@unittest.skipUnless(checks.CONNECTION_INFO_OPTION, "this system's sockets give no TCP_CONNECTION_INFO")
class WindowTest(unittest.TestCase):
    """The window check reads the window a listener on this Mac offers from a connection to it once it answered, and
    fails where the window is smaller than the least, or the listener takes no connection or does not answer."""

    # What the listener answers each request with, as the admin answers WINDOW_PROBE_REQUEST.
    ANSWER = b"HTTP/1.0 200 OK\r\n\r\n"

    def setUp(self):
        self.listener = socket.socket()
        self.addCleanup(self.listener.close)
        self.listener.bind((LOOPBACK, 0))
        self.listener.listen()
        self.address = self.listener.getsockname()
        self.requests = []
        self.answer = self.ANSWER

    def serve_one(self):
        """Accepts one connection on the listener in a thread of its own, records the request it reads in
        self.requests, and answers it with self.answer before closing it."""
        def serve():
            connection, _ = self.listener.accept()
            with connection:
                self.requests.append(connection.recv(len(checks.WINDOW_PROBE_REQUEST)))
                connection.sendall(self.answer)
        server = threading.Thread(target=serve, daemon=True)
        server.start()
        self.addCleanup(server.join)

    def check(self, least):
        """Runs the window check on PI, whose admin is the listener, with LEAST as the fewest bytes the window may
        hold, and returns its line."""
        with unittest.mock.patch.object(testloop, "answering_address", return_value=self.address), \
                unittest.mock.patch.object(checks, "WINDOW_BYTES_MIN", least):
            return checks.check_window(PI)

    def test_the_window_is_read_where_the_header_puts_it(self):
        # tcpi_maxseg comes from the same layout as tcpi_snd_wnd, and the system gives it as TCP_MAXSEG as well.
        with socket.create_connection(self.address) as connection:
            info = connection.getsockopt(socket.IPPROTO_TCP, checks.CONNECTION_INFO_OPTION,
                                         checks.CONNECTION_INFO_START.size)
            segment = connection.getsockopt(socket.IPPROTO_TCP, socket.TCP_MAXSEG)
        self.assertEqual(checks.CONNECTION_INFO_START.unpack_from(info)[MAXSEG_FIELD], segment)
        self.assertGreater(checks.offered_window(info), segment)

    def test_a_window_of_the_least_passes_and_one_smaller_fails(self):
        # Two connections to one listener can be offered different windows, so the window read is given.
        with unittest.mock.patch.object(checks, "offered_window", return_value=PI_WINDOW):
            self.serve_one()
            self.assertEqual(self.check(PI_WINDOW), "the admin offers a window of %d bytes" % PI_WINDOW)
            self.serve_one()
            with self.assertRaises(checks.CheckFailed) as raised:
                self.check(PI_WINDOW + 1)
        self.assertIn("fewer than the %d bytes" % (PI_WINDOW + 1), str(raised.exception))

    def test_the_window_is_read_once_the_admin_answered_a_request(self):
        # The SYN/ACK's window is never scaled, so the check asks first and reads the window the answer came with.
        self.serve_one()
        self.check(1)
        self.assertEqual(self.requests, [checks.WINDOW_PROBE_REQUEST])

    def test_an_admin_that_closes_without_an_answer_fails(self):
        self.answer = b""
        self.serve_one()
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check(1)
        self.assertIn("without an answer", str(raised.exception))

    def test_an_admin_that_takes_no_connection_fails(self):
        self.listener.close()
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check(1)
        self.assertIn("took no connection", str(raised.exception))


class AddressTest(unittest.TestCase):
    """The address check sets admin_address in the settings file, starts the Pi for each value, and puts the Pi's own
    file back."""

    # The Pi's own settings file: a comment, a setting the check leaves alone, and admin_address set already.
    ORIGINAL = b"# Previously's settings.\r\nvolume=80\r\nadmin_address = 1\r\n"

    def setUp(self):
        """Stands in for the admin's file route, the Pi's start and the notifications' count: every request and start
        is recorded in self.calls, and self.counts gives the count after each start, by the value last written."""
        self.calls = []
        self.counts = {checks.SETTING_ON: 1, checks.SETTING_OFF: 0}
        self.written = None

        def request(host, path, data=None, method="GET", **options):
            self.calls.append((method, path, data))
            if method == "POST":
                self.written = data
                return b"{}"
            return self.ORIGINAL

        def count(host):
            return self.counts[checks.SETTING_ON if self.written.endswith(b"=1\r\n") else checks.SETTING_OFF]

        for module, name, value in (
                (testloop, "request", request),
                (testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                (checks, "restart_pi", lambda host, who, commit, quiet: self.calls.append(("start", commit))),
                (checks, "address_notifications", count),
                (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def writes(self):
        """The bytes each POST of the settings file wrote, in their order."""
        return [call[2] for call in self.calls if call[:2] == ("POST", checks.SETTINGS_ROUTE)]

    def test_a_setting_is_replaced_and_every_other_line_kept(self):
        self.assertEqual(checks.with_setting(self.ORIGINAL, checks.ADDRESS_SETTING, checks.SETTING_OFF),
                         b"# Previously's settings.\r\nvolume=80\r\nadmin_address=0\r\n")

    def test_a_missing_setting_is_added_after_a_last_line_given_its_end(self):
        self.assertEqual(checks.with_setting(b"volume=80", checks.ADDRESS_SETTING, checks.SETTING_ON),
                         b"volume=80\r\nadmin_address=1\r\n")
        self.assertEqual(checks.with_setting(b"", checks.ADDRESS_SETTING, checks.SETTING_ON), b"admin_address=1\r\n")

    def test_a_comment_or_a_longer_key_is_no_setting_of_it(self):
        text = b"#admin_address=0\nadmin_address_old=0\n"
        self.assertEqual(checks.with_setting(text, checks.ADDRESS_SETTING, checks.SETTING_ON),
                         text + b"admin_address=1\r\n")

    def test_the_address_on_and_off_holds_and_the_file_goes_back(self):
        held = checks.check_address(PI, SESSION)
        self.assertIn("came with admin_address=1", held)
        self.assertEqual([call for call in self.calls if call[0] == "start"], [("start", KERNEL_COMMIT)] * 3)
        writes = self.writes()
        self.assertTrue(writes[0].endswith(b"admin_address=1\r\n"))
        self.assertTrue(writes[1].endswith(b"admin_address=0\r\n"))
        self.assertEqual(writes[-1], self.ORIGINAL)

    def test_no_address_with_the_setting_on_fails(self):
        self.counts[checks.SETTING_ON] = 0
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_address(PI, SESSION)
        self.assertIn("no admin notification came", str(raised.exception))
        self.assertEqual(self.writes()[-1], self.ORIGINAL)

    def test_an_address_with_the_setting_off_fails(self):
        self.counts[checks.SETTING_OFF] = 1
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_address(PI, SESSION)
        self.assertIn("with admin_address=0", str(raised.exception))
        self.assertEqual(self.writes()[-1], self.ORIGINAL)

    def test_a_failed_start_still_puts_the_file_back_and_starts_the_pi(self):
        starts = []

        def start(host, who, commit, quiet):
            starts.append(commit)
            if len(starts) == 1:
                raise checks.CheckFailed("NeXTSTEP did not start")

        with unittest.mock.patch.object(checks, "restart_pi", start), self.assertRaises(checks.CheckFailed):
            checks.check_address(PI, SESSION)
        self.assertEqual(self.writes()[-1], self.ORIGINAL)
        self.assertEqual(len(starts), 2)

    def test_the_count_is_read_from_the_structured_state(self):
        state = {checks.NOTIFICATIONS_MEMBER: {checks.ADMIN_NOTIFICATIONS_MEMBER: 2, "missing_disk": 0,
                                               "previous": 0}}
        with unittest.mock.patch.object(testloop, "system_state", return_value=state):
            self.assertEqual(checks.admin_notifications(PI), 2)

    def test_the_address_check_runs_only_where_it_is_named_and_before_the_scheduler(self):
        self.assertNotIn("address", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "address", "restart"]), ["restart", "address", "scheduler"])
        self.assertIs(checks.SESSION_CHECKS["address"], checks.check_address)


# The network the wifi tests join, as read_wifi_network() reads it: a name with a space, and a password with a capital,
# a symbol and a shifted symbol.
TEST_NETWORK = {"name": "Test Net", "password": "Pass-word!"}
# The country of the Pi's own Wi-Fi file (OWN_WIFI_FILE), which the Network panel keeps in Country.
OWN_COUNTRY = "CH"
# TEST_NETWORK with the country the Pi's own Wi-Fi file holds, as the wifi check expects it in the file the menu writes.
TEST_WIFI = {**TEST_NETWORK, "country": OWN_COUNTRY}
# The Wi-Fi file the kernel writes for TEST_NETWORK in a country (FormatWifiConfig() in core/network/wifi_config.cpp).
TEST_WIFI_FILE_FORMAT = 'country=%s\n\nnetwork={\n\tssid="Test Net"\n\tpsk="Pass-word!"\n\tkey_mgmt=WPA-PSK\n}\n'
# The Wi-Fi file the kernel writes for TEST_WIFI.
TEST_WIFI_FILE = (TEST_WIFI_FILE_FORMAT % OWN_COUNTRY).encode()
# The Pi's own Wi-Fi file, of another network.
OWN_WIFI_FILE = b'country=CH\n\nnetwork={\n\tssid="Home"\n\tpsk="own password"\n\tkey_mgmt=WPA-PSK\n}\n'
# An environment file that names TEST_NETWORK among other keys, with an `export`, both kinds of quotes, and a key set
# twice, whose last line counts.
SECRETS_TEXT = ("SUDO_PW=other\nexport SSID='Old Net'\nexport SSID=\"Test Net\"\n# WIFI_PW=commented\n"
                "WIFI_PW='Pass-word!'\n")
# The Pi's own settings file, on Ethernet.
OWN_SETTINGS = b"volume=80\r\nnetwork=ethernet\r\n"
# The Pi's .local name, which the wifi check needs.
LOCAL_PI = "next4.local"
# The lines the network logs as Wi-Fi joins a network, and where the card has no Wi-Fi file (JoinWifi() in
# boards/raspberry-pi/network/link.cpp).
WIFI_JOINED_LINE = "Nov 26 10:00:05.00 network: Wi-Fi started"
WIFI_SCAN_ONLY_LINE = "Nov 26 10:00:05.00 network: No /wpa_supplicant.conf: Wi-Fi started for scanning only"
# A scan's line with the networks it found (ScanWifi() there).
SCAN_LINE_FORMAT = "Nov 26 10:01:00.00 network: Wi-Fi scan found %d networks"
# How many networks a scan finds in the wifi tests: `3`.
NETWORKS_FOUND = 3
# The failure the wifi tests' start onto Wi-Fi raises where it is made to fail.
JOIN_FAILURE = "the Pi did not come back on Wi-Fi"
# The admin's lines for an answer cut short (WriteCutLine() in interface/admin-frame/request_log.cpp): one the Pi's log
# held before the wifi check began, and one the start onto Wi-Fi adds.
OLD_CUT_LINE = "Nov 26 09:00:00.00 admin: 10.0.0.2 GET /api/test/log 200 cut short after 1 of 2 bytes: the send broke"
WIFI_CUT_LINE = ("Nov 26 10:02:00.00 admin: 10.0.0.2 GET /api/test/log 200 cut short after 4096 of 65536 bytes: "
                 "the client took nothing within the write deadline")


class WifiKeysTest(unittest.TestCase):
    """The wifi check's keys open the Network panel, choose Wi-Fi, type the network into Name and Password with Country
    left as it is, and press Scan."""

    def test_the_keys_go_down_to_network_and_open_it(self):
        self.assertEqual(checks.keys_to_network(),
                         [(testloop.USAGE_DOWN, False)] * testloop.downs_to(testloop.ENTRY_NETWORK)
                         + [(testloop.USAGE_RETURN, False)])

    def test_wifi_is_chosen_name_and_password_emptied_and_typed_and_country_walked_past(self):
        def typed(text):
            return [(testloop.USAGE_DELETE, False)] + testloop.typed_keys(text)

        self.assertEqual(checks.keys_to_join(TEST_NETWORK),
                         [(testloop.USAGE_RIGHT, False)] * checks.WIFI_RIGHTS
                         + [(testloop.USAGE_TAB, False)] * testloop.TABS_TO_WIFI_NAME
                         + typed("Test Net") + [(testloop.USAGE_RETURN, False)]
                         + [(testloop.USAGE_RETURN, False)]
                         + typed("Pass-word!"))

    def test_scan_is_the_last_control_one_shift_tab_back_and_space_presses_it(self):
        self.assertEqual(checks.keys_to_scan(), [(testloop.USAGE_TAB, True), (testloop.USAGE_SPACE, False)])

    def test_each_key_is_pressed_with_shift_where_its_pair_says_so(self):
        pressed = []
        with unittest.mock.patch.object(testloop, "key", lambda host, usage: pressed.append(usage)), \
                unittest.mock.patch.object(testloop, "key_with_shift",
                                           lambda host, usage: pressed.append((testloop.USAGE_LEFT_SHIFT, usage))):
            checks.press_typed(LOCAL_PI, [(testloop.USAGE_TAB, True), (testloop.USAGE_SPACE, False)])
        self.assertEqual(pressed, [(testloop.USAGE_LEFT_SHIFT, testloop.USAGE_TAB), testloop.USAGE_SPACE])


class WifiNetworkTest(unittest.TestCase):
    """The wifi check reads its network from SSID and WIFI_PW of the Mac's environment file, runs nothing of it, and
    refuses a network the Network panel would refuse or no key types, without ever showing a value."""

    def written(self, text):
        """An environment file holding TEXT, removed after the test, by its path."""
        folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, folder)
        path = os.path.join(folder, "secrets")
        with open(path, "w", encoding="utf-8") as file:
            file.write(text)
        return path

    def test_ssid_and_wifi_pw_are_the_name_and_the_password_by_their_last_lines(self):
        self.assertEqual(checks.read_wifi_network(self.written(SECRETS_TEXT)), TEST_NETWORK)

    def test_only_the_keys_asked_for_are_read(self):
        self.assertEqual(checks.secret_values(SECRETS_TEXT, {"WIFI_PW"}), {"WIFI_PW": "Pass-word!"})

    def test_nothing_in_a_value_is_expanded(self):
        self.assertEqual(checks.secret_values('SSID="Net $HOME $(date)"\n', {"SSID"}), {"SSID": "Net $HOME $(date)"})

    def test_a_missing_key_or_file_is_refused_by_its_name(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.read_wifi_network(self.written("SSID='Test Net'\n"))
        self.assertIn("sets no WIFI_PW", str(raised.exception))
        self.assertNotIn("Test Net", str(raised.exception))
        with self.assertRaises(checks.CheckFailed):
            checks.read_wifi_network(os.path.join(tempfile.gettempdir(), "no-such-folder", "secrets"))

    def test_a_value_that_is_not_one_word_is_refused_by_its_key_without_the_value(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.read_wifi_network(self.written("SSID=Test Net\nWIFI_PW='Pass-word!'\n"))
        self.assertIn("SSID", str(raised.exception))
        self.assertNotIn("Net", str(raised.exception))

    def test_what_the_panel_refuses_is_named_by_its_entry_and_never_shows_the_password(self):
        for wifi, line in (({**TEST_NETWORK, "password": "short!"}, "password"),
                           ({**TEST_NETWORK, "password": "Pass-wörd!"}, "password"),
                           ({**TEST_NETWORK, "name": 'Test "Net"'}, "name"),
                           ({**TEST_NETWORK, "name": ""}, "name")):
            path = self.written("SSID=%s\nWIFI_PW=%s\n" % (checks.shlex.quote(wifi["name"]),
                                                            checks.shlex.quote(wifi["password"])))
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.read_wifi_network(path)
            self.assertIn("the %s" % line, str(raised.exception))
            self.assertNotIn(wifi["password"], str(raised.exception))

    def test_a_network_the_panel_takes_has_no_fault(self):
        self.assertIsNone(checks.wifi_fault(TEST_NETWORK))


class WifiFileTest(unittest.TestCase):
    """The wifi check reads the network the menu wrote from the Wi-Fi file and network=wifi from the settings file."""

    def test_the_file_the_kernel_writes_holds_the_network(self):
        self.assertIsNone(checks.wifi_file_fault(TEST_WIFI_FILE, TEST_WIFI))

    def test_another_network_is_named_by_its_line_without_the_file(self):
        fault = checks.wifi_file_fault(OWN_WIFI_FILE, {**TEST_WIFI, "name": "Home"})
        self.assertEqual(fault, "the Wi-Fi file has no line with the network's password")
        self.assertEqual(checks.wifi_file_fault(None, TEST_WIFI), "the card has no Wi-Fi file")

    def test_the_country_is_the_files_last_and_us_without_a_file_or_a_line(self):
        self.assertEqual(checks.wifi_country(OWN_WIFI_FILE), OWN_COUNTRY)
        self.assertEqual(checks.wifi_country(b"country=DE\n country=AT \nnetwork={\n}\n"), "AT")
        self.assertEqual(checks.wifi_country(b"network={\n}\n"), checks.WIFI_COUNTRY_DEFAULT)
        self.assertEqual(checks.wifi_country(None), checks.WIFI_COUNTRY_DEFAULT)

    def test_a_card_without_a_wifi_file_reads_as_none(self):
        refused = testloop.Refused("GET", checks.WIFI_ROUTE, 404,
                                   json.dumps({"reason": testloop.REASON_FILE_UNAVAILABLE}))
        with unittest.mock.patch.object(testloop, "request", side_effect=refused):
            self.assertIsNone(checks.wifi_file(LOCAL_PI))

    def test_any_other_refusal_is_raised(self):
        refused = testloop.Refused("GET", checks.WIFI_ROUTE, 401, json.dumps({"reason": "session.missing"}))
        with unittest.mock.patch.object(testloop, "request", side_effect=refused), \
                self.assertRaises(testloop.Refused):
            checks.wifi_file(LOCAL_PI)

    def test_a_setting_is_the_last_line_that_sets_it_without_the_spaces_around(self):
        self.assertEqual(checks.setting_value(b"network=off\r\n#network=x\nnetwork = wifi \r\n", "network"), "wifi")
        self.assertIsNone(checks.setting_value(b"volume=80\r\nnetwork_old=wifi\r\n", "network"))

    def test_wifi_joined_is_the_line_of_a_network_and_not_the_one_for_scanning_only(self):
        self.assertTrue(checks.WIFI_JOINED_PATTERN.search(log_text(OTHER_LINE, WIFI_JOINED_LINE)))
        self.assertFalse(checks.WIFI_JOINED_PATTERN.search(log_text(OTHER_LINE, WIFI_SCAN_ONLY_LINE)))


class WifiCheckTest(unittest.TestCase):
    """The wifi check joins the network through the Cockpit, reads back what the menu wrote, starts the Pi on
    Wi-Fi, scans, and puts the Pi's own settings and Wi-Fi file back, also where a step fails."""

    def setUp(self):
        """Stands in for the Pi: self.files holds its settings and Wi-Fi file by route, which the menu changes as it
        closes once the keys to join were pressed; self.log is its log since the start, which a start onto Wi-Fi and a
        press of Scan add their lines to; self.calls records the starts, the POSTs and the menu's closing in order;
        self.written is the Wi-Fi file the menu wrote, in the country the panel read from the file before; self.whole_log
        is its whole log, which holds OLD_CUT_LINE and gets WIFI_CUT_LINE at the start onto Wi-Fi."""
        self.files = {checks.SETTINGS_ROUTE: OWN_SETTINGS, checks.WIFI_ROUTE: OWN_WIFI_FILE}
        self.log = log_text(OTHER_LINE)
        self.whole_log = log_text(OLD_CUT_LINE, OTHER_LINE)
        self.calls = []
        self.joined = False
        self.written = None

        def request(host, path, data=None, method="GET", **options):
            if method == "POST":
                self.calls.append(("POST", path))
                if path == checks.REMOVE_WIFI_ROUTE:
                    self.files.pop(checks.WIFI_ROUTE, None)
                else:
                    self.files[path] = data
                return b"{}"
            if path not in self.files:
                raise testloop.Refused("GET", path, 404, json.dumps({"reason": testloop.REASON_FILE_UNAVAILABLE}))
            return self.files[path]

        def press(host, keys):
            if keys == checks.keys_to_join(TEST_NETWORK):
                self.joined = True
            elif keys == checks.keys_to_scan():
                self.log += log_text(SCAN_LINE_FORMAT % NETWORKS_FOUND)

        def close(host):
            self.calls.append(("close",))
            if self.joined:
                country = checks.wifi_country(self.files.get(checks.WIFI_ROUTE))
                self.written = (TEST_WIFI_FILE_FORMAT % country).encode()
                self.files[checks.WIFI_ROUTE] = self.written
                self.files[checks.SETTINGS_ROUTE] = checks.with_setting(OWN_SETTINGS, "network", "wifi")
                self.joined = False

        def start(host, who, commit, quiet):
            self.calls.append(("start", commit))
            on_wifi = checks.setting_value(self.files[checks.SETTINGS_ROUTE], "network") == "wifi"
            self.log = log_text(OTHER_LINE, WIFI_JOINED_LINE if on_wifi else OTHER_LINE)
            if on_wifi:
                self.whole_log += log_text(WIFI_CUT_LINE)

        for module, name, value in (
                (testloop, "request", request),
                (testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                (testloop, "log_since_start", lambda host: self.log),
                (testloop, "read_log", lambda host: self.whole_log),
                (testloop, "read_older_log", lambda host: ""),
                (testloop, "POLL_SECONDS", QUICK_POLL_SECONDS),
                (checks, "read_wifi_network", lambda: dict(TEST_NETWORK)),
                (checks, "require_nextstep_without_menu", lambda host: None),
                (checks, "open_menu_with_pointer_home", lambda host: None),
                (checks, "keep_picture", lambda host, folder, name: None),
                (checks, "press_typed", press),
                (checks, "close_menu", close),
                (checks, "menu_closed", lambda host: MENU_CLOSED),
                (checks, "restart_pi", start),
                (checks, "wait_for_network_lines", lambda host: None),
                (checks, "WIFI_WRITE_WAIT_SECONDS", QUICK_SECONDS),
                (checks, "WIFI_SCAN_WAIT_SECONDS", QUICK_SECONDS),
                (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)
        folder = tempfile.mkdtemp(prefix="checks-wifi-test-")
        self.addCleanup(shutil.rmtree, folder)
        made = unittest.mock.patch.object(tempfile, "mkdtemp", lambda prefix: folder)
        made.start()
        self.addCleanup(made.stop)
        self.answers = os.path.join(folder, checks.ANSWERS_FILE)
        self.addCleanup(testloop.RECORDS.clear)

    def kept(self):
        """The text of the answers file the check kept."""
        with open(self.answers, encoding="utf-8") as answers:
            return answers.read()

    def test_the_answers_and_the_pis_new_cut_lines_are_kept_and_named(self):
        held = checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn(self.answers, held)
        self.assertIn("0 cut short", held)
        self.assertIn("1 line(s) of the Pi's log for an answer cut short", held)
        self.assertIn(WIFI_CUT_LINE, self.kept())
        self.assertNotIn(OLD_CUT_LINE, self.kept())
        self.assertNotIn(LOCAL_PI, testloop.RECORDS)

    def test_a_check_that_fails_keeps_the_answers_too(self):
        with unittest.mock.patch.object(checks, "WIFI_JOINED_PATTERN", checks.re.compile("never logged")), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn(self.answers, str(raised.exception))
        self.assertIn(WIFI_CUT_LINE, self.kept())

    def test_the_mark_of_a_cut_line_is_the_admins(self):
        self.assertEqual(checks.cut_lines(log_text(OTHER_LINE, WIFI_CUT_LINE), checks.cut_short_mark()),
                         [WIFI_CUT_LINE])

    def test_the_network_is_joined_scanned_and_the_pis_own_files_go_back(self):
        held = checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn("a scan found %d network(s)" % NETWORKS_FOUND, held)
        self.assertNotIn(TEST_WIFI["password"], held)
        self.assertEqual([call for call in self.calls if call[0] == "start"], [("start", KERNEL_COMMIT)] * 2)
        self.assertEqual(self.files, {checks.SETTINGS_ROUTE: OWN_SETTINGS, checks.WIFI_ROUTE: OWN_WIFI_FILE})

    def test_a_card_that_had_no_wifi_file_has_none_again(self):
        del self.files[checks.WIFI_ROUTE]
        checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn(b"country=%s\n" % checks.WIFI_COUNTRY_DEFAULT.encode(), self.written)
        self.assertIn(("POST", checks.REMOVE_WIFI_ROUTE), self.calls)
        self.assertNotIn(checks.WIFI_ROUTE, self.files)

    def test_a_wifi_file_that_stays_on_a_card_that_had_none_fails_after_the_start(self):
        del self.files[checks.WIFI_ROUTE]
        request = testloop.request

        def keeping(host, path, data=None, method="GET", **options):
            if path == checks.REMOVE_WIFI_ROUTE:
                return b"{}"
            return request(host, path, data, method, **options)

        with unittest.mock.patch.object(testloop, "request", keeping), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn("still on the card", str(raised.exception))
        self.assertNotIn(TEST_WIFI["password"], str(raised.exception))
        self.assertEqual([call for call in self.calls if call[0] == "start"], [("start", KERNEL_COMMIT)] * 2)

    def test_a_wifi_file_that_is_not_the_one_the_card_had_fails_after_the_start(self):
        request = testloop.request

        def altering(host, path, data=None, method="GET", **options):
            if method == "POST" and path == checks.WIFI_ROUTE and data == OWN_WIFI_FILE:
                return request(host, path, data + b"#", method, **options)
            return request(host, path, data, method, **options)

        with unittest.mock.patch.object(testloop, "request", altering), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn("is not the one it had before", str(raised.exception))
        self.assertEqual([call for call in self.calls if call[0] == "start"], [("start", KERNEL_COMMIT)] * 2)

    def test_a_host_other_than_the_local_name_is_refused_before_anything_changes(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(PI, SESSION)
        self.assertIn(checks.LOCAL_SUFFIX, str(raised.exception))
        self.assertEqual(self.calls, [])

    def test_a_menu_that_writes_nothing_fails_without_a_start_onto_wifi(self):
        with unittest.mock.patch.object(checks, "close_menu", lambda host: self.calls.append(("close",))), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn("the Wi-Fi file has no line with the network's name", str(raised.exception))
        self.assertEqual([call for call in self.calls if call[0] == "start"], [("start", KERNEL_COMMIT)])
        self.assertEqual(self.files[checks.WIFI_ROUTE], OWN_WIFI_FILE)

    def test_a_start_that_fails_still_puts_the_files_back_and_starts_the_pi(self):
        starts = []

        def start(host, who, commit, quiet):
            starts.append(commit)
            if len(starts) == 1:
                raise checks.CheckFailed(JOIN_FAILURE)

        with unittest.mock.patch.object(checks, "restart_pi", start), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn(JOIN_FAILURE, str(raised.exception))
        self.assertIn(MENU_CLOSED, str(raised.exception))
        self.assertEqual(len(starts), 2)
        self.assertEqual(self.files, {checks.SETTINGS_ROUTE: OWN_SETTINGS, checks.WIFI_ROUTE: OWN_WIFI_FILE})

    def test_a_start_onto_wifi_without_its_line_fails(self):
        with unittest.mock.patch.object(checks, "WIFI_JOINED_PATTERN", checks.re.compile("never logged")), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn('no line "Wi-Fi started"', str(raised.exception))

    def test_a_scan_that_finds_nothing_fails(self):
        def press(host, keys):
            if keys == checks.keys_to_join(TEST_NETWORK):
                self.joined = True
            elif keys == checks.keys_to_scan():
                self.log += log_text(SCAN_LINE_FORMAT % 0)

        with unittest.mock.patch.object(checks, "press_typed", press), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_wifi(LOCAL_PI, SESSION)
        self.assertIn("the scan found no network", str(raised.exception))
        self.assertEqual(self.files, {checks.SETTINGS_ROUTE: OWN_SETTINGS, checks.WIFI_ROUTE: OWN_WIFI_FILE})

    def test_the_wifi_check_runs_only_where_it_is_named(self):
        self.assertIs(checks.SESSION_CHECKS["wifi"], checks.check_wifi)
        self.assertIn("wifi", checks.ALL_CHECKS)
        self.assertNotIn("wifi", checks.DEFAULT_CHECKS)


# What `/sbin/ping -c 3 -i 0.01 -n --apple-time 127.0.0.1` printed on this Mac (2026-11-26): its header, three replies,
# and its statistics.
PING_OUTPUT = ("PING 127.0.0.1 (127.0.0.1): 56 data bytes\n"
               "15:24:25.913731 64 bytes from 127.0.0.1: icmp_seq=0 ttl=64 time=0.067 ms\n"
               "15:24:25.923821 64 bytes from 127.0.0.1: icmp_seq=1 ttl=64 time=0.058 ms\n"
               "15:24:25.936340 64 bytes from 127.0.0.1: icmp_seq=2 ttl=64 time=0.068 ms\n"
               "\n"
               "--- 127.0.0.1 ping statistics ---\n"
               "3 packets transmitted, 3 packets received, 0.0% packet loss\n"
               "round-trip min/avg/max/stddev = 0.058/0.064/0.068/0.004 ms\n")
# The date that output is read on.
PING_DAY = datetime.date(2026, 11, 26)
# A reply just before midnight and one just after it, in the form of PING_OUTPUT's, and the seconds between them:
# `0.01`.
BEFORE_MIDNIGHT_LINE = "23:59:59.995000 64 bytes from 10.0.0.4: icmp_seq=7 ttl=64 time=1.500 ms"
AFTER_MIDNIGHT_LINE = "00:00:00.005000 64 bytes from 10.0.0.4: icmp_seq=8 ttl=64 time=1.250 ms"
ACROSS_MIDNIGHT_SECONDS = 0.01
# What ping prints for a ping that got no reply within its time: `Request timeout for icmp_seq 9`.
PING_TIMEOUT_LINE = "Request timeout for icmp_seq 9"
# The pings in HoldPingsTest: sent every 10 ms (`0.01`), from 100 s since the epoch for 5 s, each answered after 2 ms
# (`2.0`), and one hold from 101 s to 103 s.
TEST_PING_INTERVAL = 0.01
TEST_PING_START = 100.0
TEST_PING_SECONDS = 5
TEST_PING_MILLISECONDS = 2.0
TEST_HOLD = (101.0, 103.0)
# A stall inside that hold, from 101.2 s to 103.1 s, in which no reply arrives: `1900` ms long.
STALL = (101.2, 103.1)
# The longest round trip of a ping under way during the hold, in milliseconds: `9.0`.
LONGEST_TRIP = 9.0
# The hold CardHoldTest's reads wait for, in milliseconds, which keeps the tests quick: `50`. How long its read of a
# hold that was taken waits, in seconds: `0.06`, more than the hold.
QUICK_HOLD_MS = 50
TAKEN_READ_SECONDS = 0.06
# The wall clock in CardHoldTest's test of a wall clock that lags the monotonic one, in seconds since the epoch: `100.0`,
# where it stands still while the read waits.
STILL_WALL_CLOCK = 100.0


def ping_series(start=TEST_PING_START, seconds=TEST_PING_SECONDS, leave_out=None, longest=None):
    """The replies to pings sent every TEST_PING_INTERVAL from START for SECONDS, each answered after
    TEST_PING_MILLISECONDS: none for a ping whose reply would arrive inside LEAVE_OUT, a (start, end) where it is
    given, and the one sent nearest the middle of TEST_HOLD answered after LONGEST ms where that is given."""
    replies = []
    middle = round((sum(TEST_HOLD) / 2 - start) / TEST_PING_INTERVAL)
    for sequence in range(round(seconds / TEST_PING_INTERVAL)):
        milliseconds = longest if longest is not None and sequence == middle else TEST_PING_MILLISECONDS
        received = start + sequence * TEST_PING_INTERVAL + milliseconds / checks.MILLISECONDS_PER_SECOND
        if leave_out is None or not leave_out[0] < received < leave_out[1]:
            replies.append(checks.PingReply(received, sequence, milliseconds))
    return replies


class PingRepliesTest(unittest.TestCase):
    """The card-hold check reads the replies ping prints with --apple-time, with the day they arrived on."""

    def test_the_replies_are_read_and_the_rest_left_out(self):
        replies = checks.ping_replies(PING_OUTPUT, PING_DAY)
        self.assertEqual([(reply.sequence, reply.milliseconds) for reply in replies], [(0, 0.067), (1, 0.058), (2, 0.068)])
        first = datetime.datetime(2026, 11, 26, 15, 24, 25, 913731).timestamp()
        self.assertAlmostEqual(replies[0].received, first, places=6)
        self.assertAlmostEqual(replies[2].received - replies[0].received, 0.022609, places=6)

    def test_a_reply_past_midnight_arrived_on_the_next_day(self):
        before, after = checks.ping_replies("\n".join([BEFORE_MIDNIGHT_LINE, AFTER_MIDNIGHT_LINE]), PING_DAY)
        self.assertAlmostEqual(after.received - before.received, ACROSS_MIDNIGHT_SECONDS, places=6)

    def test_a_timeout_and_a_second_reply_to_a_sequence_number_are_left_out(self):
        text = "\n".join([BEFORE_MIDNIGHT_LINE, BEFORE_MIDNIGHT_LINE + " (DUP!)", PING_TIMEOUT_LINE])
        self.assertEqual(len(checks.ping_replies(text, PING_DAY)), 1)


class HoldPingsTest(unittest.TestCase):
    """The card-hold check's gaps, round trips and lost pings over its holds."""

    def test_pings_that_go_on_through_the_hold_show_the_interval_and_the_longest_trip(self):
        pings = checks.hold_pings(ping_series(longest=LONGEST_TRIP), [TEST_HOLD], TEST_PING_INTERVAL)
        self.assertAlmostEqual(pings.gap_ms, TEST_PING_INTERVAL * checks.MILLISECONDS_PER_SECOND + LONGEST_TRIP
                               - TEST_PING_MILLISECONDS, places=3)
        self.assertEqual((pings.rtt_ms, pings.lost), (LONGEST_TRIP, 0))

    def test_a_stall_inside_the_hold_shows_as_its_gap_and_its_pings_as_lost(self):
        replies = ping_series(leave_out=STALL)
        pings = checks.hold_pings(replies, [TEST_HOLD], TEST_PING_INTERVAL)
        # The gap runs from the last reply before the stall to the first after it, and the pings sent inside the hold
        # whose replies fell into the stall are lost.
        before = max(reply.received for reply in replies if reply.received <= STALL[0])
        after = min(reply.received for reply in replies if reply.received >= STALL[1])
        self.assertAlmostEqual(pings.gap_ms, (after - before) * checks.MILLISECONDS_PER_SECOND, places=3)
        answered = {reply.sequence for reply in replies}
        sent = (TEST_PING_START + sequence * TEST_PING_INTERVAL for sequence in range(max(answered)) if sequence not in answered)
        self.assertEqual(pings.lost, sum(TEST_HOLD[0] <= moment <= TEST_HOLD[1] for moment in sent))
        self.assertGreater(pings.lost, 0)

    def test_pings_lost_outside_every_hold_do_not_count(self):
        pings = checks.hold_pings(ping_series(leave_out=(103.5, 104.0)), [TEST_HOLD], TEST_PING_INTERVAL)
        self.assertEqual(pings.lost, 0)
        self.assertLess(pings.gap_ms, checks.REPLY_GAP_MS_MAX)

    def test_pings_that_stop_before_the_hold_ends_show_the_gap_up_to_its_end(self):
        replies = ping_series(seconds=STALL[0] - TEST_PING_START)
        pings = checks.hold_pings(replies, [TEST_HOLD], TEST_PING_INTERVAL)
        self.assertAlmostEqual(pings.gap_ms, (TEST_HOLD[1] - replies[-1].received) * checks.MILLISECONDS_PER_SECOND,
                               places=3)

    def test_no_reply_during_any_hold_has_no_round_trip(self):
        replies = ping_series(seconds=TEST_HOLD[0] - TEST_PING_START - TEST_PING_INTERVAL)
        self.assertIsNone(checks.hold_pings(replies, [TEST_HOLD], TEST_PING_INTERVAL).rtt_ms)


class PingerTest(unittest.TestCase):
    """The pinger pings this Mac's own address, waits for a reply, and leaves neither its process nor its file."""

    def test_a_reply_comes_and_the_process_and_its_file_are_gone_after_the_block(self):
        with checks.Pinger(LOOPBACK) as pinger:
            replies = pinger.wait_for(bool, "no reply")
        self.assertGreater(len(replies), 0)
        self.assertIsNotNone(pinger.process.returncode)
        self.assertFalse(os.path.exists(pinger.path))

    def test_a_ping_that_ends_fails_with_what_it_printed(self):
        with unittest.mock.patch.object(checks, "PING_INTERVAL_SECONDS", 0.001), \
                self.assertRaises(checks.CheckFailed) as raised, checks.Pinger(LOOPBACK) as pinger:
            pinger.wait_for(bool, "no reply")
        self.assertIn("interval too short", str(raised.exception))


class CardHoldTest(unittest.TestCase):
    """The card-hold check asks for a hold again where its read came back early or the route refused it as pending,
    and holds only where the replies kept coming. The admin is played by stand-ins: a read of config.txt waits
    TAKEN_READ_SECONDS where READS says the hold was taken, and the route refuses the next REFUSALS."""

    def setUp(self):
        self.reads = []
        self.refusals = []
        self.posts = []
        for module, name, value in ((testloop, "request", self.request),
                                    (testloop, "firmware_config", self.firmware_config),
                                    (checks, "CARD_HOLD_MS", QUICK_HOLD_MS),
                                    (checks, "CARD_HOLD_PENDING_SECONDS", 0)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def request(self, host, path, data=None, method="GET", **options):
        """testloop.request() for the hold route: the next of REFUSALS, or an answer of `{"ok":true}`."""
        self.posts.append((path, data, method))
        if self.refusals:
            raise testloop.Refused(method, path, 409, json.dumps({"reason": self.refusals.pop(0)}))
        return b'{"ok":true}'

    def firmware_config(self, host):
        """testloop.firmware_config(): waits TAKEN_READ_SECONDS where the next of READS is true, or where none is left."""
        if not self.reads or self.reads.pop(0):
            time.sleep(TAKEN_READ_SECONDS)
        return ""

    def test_a_read_that_waits_for_the_hold_takes_it_at_once(self):
        (start, end), waited = checks.taken_hold(PI)
        self.assertGreaterEqual(waited, TAKEN_READ_SECONDS)
        self.assertGreaterEqual(end - start, waited)
        self.assertEqual(self.posts, [("%s?%s=%d" % (checks.CARD_HOLD_ROUTE, checks.CARD_HOLD_MS_KEY, QUICK_HOLD_MS),
                                       b"", "POST")])

    def test_the_hold_spans_the_wait_where_the_wall_clock_lags(self):
        with unittest.mock.patch.object(checks.time, "time", return_value=STILL_WALL_CLOCK):
            (start, end), waited = checks.taken_hold(PI)
        self.assertEqual(start, STILL_WALL_CLOCK)
        self.assertGreaterEqual(end - start, waited)

    def test_an_early_read_and_a_pending_hold_are_tried_again(self):
        self.reads = [False]
        self.refusals = [checks.REASON_CARD_HOLD_PENDING]
        checks.taken_hold(PI)
        self.assertEqual(len(self.posts), 3)

    def test_no_hold_taken_within_the_tries_fails_and_says_why(self):
        self.reads = [False] * checks.CARD_HOLD_TRIES
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.taken_hold(PI)
        self.assertIn("took no hold of %d ms in %d tries" % (QUICK_HOLD_MS, checks.CARD_HOLD_TRIES), str(raised.exception))

    def test_another_refusal_passes_on(self):
        self.refusals = ["test.card-hold-ms"]
        with self.assertRaises(testloop.Refused):
            checks.taken_hold(PI)

    # The address PI answers at in check(), a second one its name resolves to: `10.0.0.104` on the admin's port.
    ANSWERING_ADDRESS = ("10.0.0.104", testloop.DEFAULT_ADMIN_PORT)

    def check(self, replies):
        """check_card_hold() where PI answers at ANSWERING_ADDRESS, every hold is TEST_HOLD, its read waited
        TAKEN_READ_SECONDS, and ping printed REPLIES. The stand-in for Pinger is kept in self.pinger_class."""
        pinger = unittest.mock.MagicMock()
        pinger.__enter__.return_value.wait_for.return_value = replies
        with unittest.mock.patch.object(checks, "Pinger", return_value=pinger) as self.pinger_class, \
                unittest.mock.patch.object(testloop, "answering_address", return_value=self.ANSWERING_ADDRESS), \
                unittest.mock.patch.object(checks, "taken_hold", return_value=(TEST_HOLD, TAKEN_READ_SECONDS)):
            return checks.check_card_hold(PI)

    def test_ping_goes_to_the_address_the_admin_answers_at(self):
        self.check(ping_series())
        self.pinger_class.assert_called_once_with(self.ANSWERING_ADDRESS[0])

    def test_replies_that_keep_coming_hold_and_give_the_line(self):
        self.assertEqual(self.check(ping_series(longest=LONGEST_TRIP)),
                         "5 holds of 50 ms, read waited 0.06 to 0.06 s, longest reply gap 17 ms, longest RTT 9 ms, 0 lost")

    def test_a_stall_fails_with_its_gap(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check(ping_series(leave_out=STALL))
        # The stall of 1900 ms and the interval between the replies around it.
        self.assertIn("longest reply gap 1910 ms", str(raised.exception))

    def test_it_runs_only_where_named_and_after_the_window_check(self):
        self.assertNotIn("card-hold", checks.DEFAULT_CHECKS)
        self.assertIs(checks.CHECKS["card-hold"], checks.check_card_hold)
        self.assertEqual(checks.chosen_checks(["scheduler", "card-hold", "window"]), ["window", "card-hold", "scheduler"])


# The clock of the recordings in LogHoldTest, in counts a second: `1000000`, so a count is a microsecond and a gap of
# 1000 counts is 1 ms.
RECORDING_CLOCK_HZ = 1000000
# The counts of the begins of the NeXT frame mark on the core that runs the emulator in LogHoldTest: 16 ms apart, then a
# gap of 30 ms, a gap of 1500 ms and a gap of 16 ms, as a hold of the log file's writer that stalled the frames once
# would leave them.
FRAME_TICKS = (0, 16000, 46000, 1546000, 1562000)
# The longest and the second longest gap those begins show, in milliseconds.
FRAME_LONGEST_MS = 1500
FRAME_SECOND_MS = 30
# The marks LogHoldTest's recordings name, with the frame mark second so its index is not 0, and the index of the other
# mark.
TEST_MARK_NAMES = ("Admin request", checks.NEXT_FRAME_MARK_NAME)
OTHER_MARK = 0
FRAME_MARK = 1
# The words LogHoldTest's records are made of: a record's length and kind in a head, and the length of a mark.
TEST_MARK_WORDS = profiler_recording.MARK_WORDS
# The bytes the stop of a recording answers in LogHoldTest, and the host's profiler stand-ins are told.
TEST_RECORDING_BYTES = 4096


def mark_words(kind, ticks, mark):
    """The words of a mark record of KIND (a profiler_recording.Kind) at the count TICKS for the step MARK: the head
    with its length, kind and step, and the low and high halves of the time."""
    head = (TEST_MARK_WORDS | kind << profiler_recording.KIND_SHIFT | mark << profiler_recording.MARK_SHIFT)
    return [head, ticks & 0xFFFFFFFF, ticks >> profiler_recording.WORD_BITS]


def core_of(begin_ticks, others=()):
    """A profiler_recording.Core whose records are a begin of the frame mark at each of BEGIN_TICKS, a frame mark's
    end after each, and the marks of the other step and the kinds that are no begin in OTHERS, a list of (kind, ticks)."""
    words = []
    for ticks in begin_ticks:
        words += mark_words(profiler_recording.Kind.MARK_BEGIN, ticks, FRAME_MARK)
        words += mark_words(profiler_recording.Kind.MARK_END, ticks + 1, FRAME_MARK)
    for kind, ticks in others:
        words += mark_words(kind, ticks, OTHER_MARK)
    return profiler_recording.Core(len(words), 0, profiler_recording.GuestCpu.NONE, array.array(profiler_recording.WORD_TYPE, words))


def recording_of(*cores, marks=TEST_MARK_NAMES):
    """A profiler_recording.Recording of CORES, named MARKS, on the clock of RECORDING_CLOCK_HZ."""
    return profiler_recording.Recording("abc1234", "Raspberry Pi 5", RECORDING_CLOCK_HZ, 10000, tuple(marks), tuple(cores))


class FrameGapsTest(unittest.TestCase):
    """The gaps between the begins of the NeXT frame mark in a recording, and what passes the log-hold check."""

    def test_the_two_longest_gaps_come_from_the_core_with_the_most_frames(self):
        quiet = core_of(FRAME_TICKS[:2], others=[(profiler_recording.Kind.MARK_BEGIN, 0)])
        busy = core_of(FRAME_TICKS, others=[(profiler_recording.Kind.MARK_BEGIN, 5000000)])
        for cores in ((quiet, busy), (busy, quiet)):
            self.assertEqual(checks.frame_gaps(recording_of(*cores)),
                             checks.FrameGaps(len(FRAME_TICKS), FRAME_LONGEST_MS, FRAME_SECOND_MS))

    def test_only_begins_of_the_frame_mark_count(self):
        core = core_of([], others=[(profiler_recording.Kind.MARK_BEGIN, 0), (profiler_recording.Kind.MARK_END, 9000000)])
        self.assertEqual(checks.frame_gaps(recording_of(core)), checks.FrameGaps(0, 0, 0))

    def test_a_recording_that_names_no_frame_mark_holds_no_frames(self):
        self.assertEqual(checks.frame_gaps(recording_of(core_of(FRAME_TICKS), marks=(TEST_MARK_NAMES[OTHER_MARK],))),
                         checks.FrameGaps(0, 0, 0))

    def test_one_frame_and_two_frames_leave_the_missing_gaps_at_zero(self):
        self.assertEqual(checks.frame_gaps(recording_of(core_of(FRAME_TICKS[:1]))), checks.FrameGaps(1, 0, 0))
        self.assertEqual(checks.frame_gaps(recording_of(core_of(FRAME_TICKS[:2]))), checks.FrameGaps(2, 16, 0))

    def test_a_gap_under_the_bound_passes_and_one_at_it_fails(self):
        self.assertIsNone(checks.log_hold_failure(checks.FrameGaps(10, checks.FRAME_GAP_MS_MAX - 1, 20)))
        self.assertIn("less than %d ms apart" % checks.FRAME_GAP_MS_MAX,
                      checks.log_hold_failure(checks.FrameGaps(10, checks.FRAME_GAP_MS_MAX, 20)))

    def test_no_frame_at_all_fails(self):
        self.assertIn("no frame was seen", checks.log_hold_failure(checks.FrameGaps(0, 0, 0)))

    def test_the_line_gives_the_holds_the_frames_and_the_two_longest_gaps(self):
        self.assertEqual(checks.log_hold_text(3, checks.FrameGaps(1432, 33.6, 32.5)),
                         "3 holds of %d ms, 1432 frames, longest gap between two frames 34 ms, second longest 32 ms"
                         % checks.LOG_HOLD_MS)


class LogHoldTest(unittest.TestCase):
    """The log-hold check asks for its holds, one more request after the last, and reads the frames of the recording
    its profiler made. The admin is played by stand-ins: the route refuses the next REFUSALS by their reason, and the
    profiler hands over RECORDING."""

    def setUp(self):
        self.refusals = []
        self.requests = []
        self.calls = []
        self.recording = recording_of(core_of(FRAME_TICKS[:2]))
        self.stop_refused = False
        for module, name, value in ((testloop, "request", self.request),
                                    (checks.profiler, "start", lambda host, period: self.calls.append(("start", period))),
                                    (checks.profiler, "stop", self.stop),
                                    (checks.profiler, "download", self.download),
                                    (checks.profiler_recording, "read", lambda data: self.recording),
                                    (time, "sleep", lambda seconds: self.calls.append(("sleep", seconds)))):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def request(self, host, path, data=None, method="GET", **options):
        """testloop.request() for the hold route: the next of REFUSALS, or an answer of `{"ok":true}`."""
        self.requests.append((path, data, method))
        if self.refusals:
            reason = self.refusals.pop(0)
            if reason is not None:
                raise testloop.Refused(method, path, 409, json.dumps({"reason": reason}))
        return b'{"ok":true}'

    def stop(self, host):
        """profiler.stop(): the answer of a stopped recording, or a refusal where stop_refused is set."""
        self.calls.append(("stop",))
        if self.stop_refused:
            raise testloop.Refused("POST", profiler.STOP_ROUTE, 409, json.dumps({"reason": profiler.REASON_NOT_RECORDING}))
        return {profiler.BYTES_KEY: TEST_RECORDING_BYTES}

    def download(self, host, expected_bytes=None):
        """profiler.download(): the bytes of a recording, which the stand-in for the reader does not read."""
        self.calls.append(("download", expected_bytes))
        return b""

    def test_every_hold_is_asked_for_and_waited_out_and_one_more_request_follows(self):
        self.assertEqual(checks.check_log_hold(PI), "%d holds of %d ms, 2 frames, longest gap between two frames 16 ms, "
                                                    "second longest 0 ms" % (checks.LOG_HOLD_ROUNDS, checks.LOG_HOLD_MS))
        holds = ["%s?%s=%d" % (checks.LOG_HOLD_ROUTE, checks.LOG_HOLD_MS_KEY, checks.LOG_HOLD_MS)] * checks.LOG_HOLD_ROUNDS
        holds.append("%s?%s=%d" % (checks.LOG_HOLD_ROUTE, checks.LOG_HOLD_MS_KEY, checks.LOG_HOLD_MS_MIN))
        self.assertEqual(self.requests, [(path, b"", "POST") for path in holds])
        waits = [call[1] for call in self.calls if call[0] == "sleep"]
        self.assertEqual(waits, [checks.LOG_HOLD_MS / checks.MILLISECONDS_PER_SECOND + checks.LOG_HOLD_MARGIN_SECONDS]
                         * checks.LOG_HOLD_ROUNDS)
        self.assertEqual([call[0] for call in self.calls if call[0] != "sleep"], ["start", "stop", "download"])
        self.assertEqual(self.calls[0], ("start", checks.LOG_HOLD_PROFILE_PERIOD_US))
        self.assertIn(("download", TEST_RECORDING_BYTES), self.calls)

    def test_a_hold_refused_as_pending_after_the_first_round_names_the_hold_before_it(self):
        self.refusals = [None, checks.REASON_LOG_HOLD_PENDING]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_log_hold(PI)
        self.assertIn("never took the hold of round 1", str(raised.exception))
        self.assertEqual(self.calls[-1], ("stop",))

    def test_the_request_after_the_last_round_refused_as_pending_names_the_last_hold(self):
        self.refusals = [None] * checks.LOG_HOLD_ROUNDS + [checks.REASON_LOG_HOLD_PENDING]
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_log_hold(PI)
        self.assertIn("never took the hold of round %d" % checks.LOG_HOLD_ROUNDS, str(raised.exception))
        self.assertNotIn(("download", TEST_RECORDING_BYTES), self.calls)

    def test_another_refusal_passes_on_and_the_recording_is_stopped(self):
        self.refusals = ["test.log-hold-ms"]
        with self.assertRaises(testloop.Refused):
            checks.check_log_hold(PI)
        self.assertEqual(self.calls, [("start", checks.LOG_HOLD_PROFILE_PERIOD_US), ("stop",)])

    def test_a_stop_refused_while_a_step_failed_leaves_the_failure_as_it_was(self):
        self.refusals = [checks.REASON_LOG_HOLD_PENDING]
        self.stop_refused = True
        with self.assertRaises(checks.CheckFailed):
            checks.check_log_hold(PI)

    def test_a_frame_stalled_for_the_whole_hold_fails_with_the_line(self):
        self.recording = recording_of(core_of(FRAME_TICKS))
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_log_hold(PI)
        self.assertIn("5 frames, longest gap between two frames %d ms, second longest %d ms" % (FRAME_LONGEST_MS, FRAME_SECOND_MS),
                      str(raised.exception))

    def test_a_recording_without_frames_fails(self):
        self.recording = recording_of(core_of([]))
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_log_hold(PI)
        self.assertIn("no frame was seen", str(raised.exception))

    def test_bytes_that_are_no_recording_fail_the_check(self):
        with unittest.mock.patch.object(checks.profiler_recording, "read",
                                        side_effect=profiler_recording.RecordingError("too short")):
            with self.assertRaises(checks.CheckFailed) as raised:
                checks.check_log_hold(PI)
        self.assertIn("cannot be read: too short", str(raised.exception))

    def test_it_runs_only_where_named_and_after_the_card_hold_check(self):
        self.assertNotIn("log-hold", checks.DEFAULT_CHECKS)
        self.assertIs(checks.CHECKS["log-hold"], checks.check_log_hold)
        self.assertEqual(checks.chosen_checks(["scheduler", "log-hold", "card-hold", "window"]),
                         ["window", "card-hold", "log-hold", "scheduler"])


class UtcpTest(unittest.TestCase):
    """The utcp check turns the switch UTCP off and on in the Cockpit, reads the setup while it is off, and puts the
    Pi's own settings file back."""

    # The Pi's own settings file, which the check puts back.
    ORIGINAL = b"volume=80\r\n"

    def setUp(self):
        """Stands in for the Pi: Space turns UTCP while self.turns is above 0, counting it down, and the structured
        state is refused with UTCP_UNAVAILABLE_REASON while UTCP is off. Every key, request and start is recorded in
        self.calls, the menu's steps pass, and no wait sleeps."""
        self.calls = []
        self.open = True
        self.turns = 2

        def key(host, usage):
            self.calls.append(("key", usage))
            if usage == testloop.USAGE_SPACE and self.turns > 0:
                self.turns -= 1
                self.open = not self.open

        def system_state(host):
            if not self.open:
                raise testloop.Refused("GET", testloop.SYSTEM_STATE_ROUTE, 503,
                                       json.dumps({"reason": checks.UTCP_UNAVAILABLE_REASON}))
            return {}

        def request(host, path, data=None, method="GET", **options):
            self.calls.append((method, path, data, self.open))
            if path == checks.SETUP_ROUTE:
                return json.dumps({checks.SYSTEMS_MEMBER: [{}, {}]}).encode("utf-8")
            return b"{}" if method == "POST" else self.ORIGINAL

        for module, name, value in (
                (testloop, "key", key),
                (testloop, "system_state", system_state),
                (testloop, "request", request),
                (testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                (testloop, "shows", lambda host, name: True),
                (testloop, "close_f12_menu", lambda host: self.calls.append(("closed",))),
                (checks, "require_nextstep_without_menu", lambda host: None),
                (checks, "open_menu_alone", lambda host: None),
                (checks, "close_menu", lambda host: self.calls.append(("closed",))),
                (checks, "restart_pi", lambda host, who, commit, quiet: self.calls.append(("start", commit))),
                (checks, "note", lambda text: None),
                (checks, "MENU_WAIT_SECONDS", 0),
                (checks.time, "sleep", lambda seconds: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def keys(self):
        """The keys pressed, in their order."""
        return [call[1] for call in self.calls if call[0] == "key"]

    def starts(self):
        """The Pi's starts, by the commit each asked for."""
        return [call for call in self.calls if call[0] == "start"]

    def test_utcp_off_and_on_holds_and_the_file_goes_back_without_a_start(self):
        held = checks.check_utcp(PI, SESSION)
        self.assertIn("the setup answered then with 2 system(s)", held)
        self.assertEqual(self.keys(), checks.keys_to_utcp() + [testloop.USAGE_SPACE] * 2)
        self.assertIn(("GET", checks.SETUP_ROUTE, None, False), self.calls)
        self.assertEqual(self.calls[-1], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL, True))
        self.assertEqual(self.starts(), [])

    def test_the_keys_reach_the_third_control_of_the_administration_panel(self):
        self.assertEqual(checks.keys_to_utcp()[-3:],
                         [testloop.USAGE_RETURN, testloop.USAGE_TAB, testloop.USAGE_TAB])

    def test_routes_that_still_answer_fail_and_the_pi_starts_again(self):
        self.turns = 0
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_utcp(PI, SESSION)
        self.assertIn("still answered", str(raised.exception))
        self.assertIn("UTCP is on and the Cockpit closed", str(raised.exception))
        self.assertEqual(self.calls[-2][:3], ("POST", checks.SETTINGS_ROUTE, self.ORIGINAL))
        self.assertEqual(self.starts(), [("start", KERNEL_COMMIT)])

    def test_a_switch_left_off_is_turned_on_again_before_the_file_goes_back(self):
        self.turns = 1
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_utcp(PI, SESSION)
        self.assertIn("did not answer again", str(raised.exception))
        self.assertIn("UTCP could not be turned on again", str(raised.exception))
        self.turns = 2
        self.open = False
        self.calls.clear()
        self.assertEqual(checks.utcp_recovered(PI), "UTCP is on and the Cockpit closed")
        self.assertEqual(self.keys(), [testloop.USAGE_SPACE])
        self.assertTrue(self.open)

    def test_another_refusal_is_not_utcp_off(self):
        refusal = testloop.Refused("GET", testloop.SYSTEM_STATE_ROUTE, 403, json.dumps({"reason": "test.other"}))
        with unittest.mock.patch.object(testloop, "system_state", side_effect=refusal), \
                self.assertRaises(testloop.Refused):
            checks.utcp_open(PI)

    def test_the_utcp_check_runs_only_where_it_is_named_and_after_the_address_check(self):
        self.assertNotIn("utcp", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "utcp", "address"]), ["address", "utcp", "scheduler"])
        self.assertIs(checks.SESSION_CHECKS["utcp"], checks.check_utcp)


class ListedFilesCheckTest(unittest.TestCase):
    """The listed-files check downloads every file of the admin's list under its name, uploads and puts back the ones
    the admin replaces, and finds every refusal the admin owes."""

    # The cookie the stand-in admin takes as signed in.
    COOKIE = "prvsly_session=listed-files-test"
    # The most a request's body may hold before the admin's frame refuses it: `65536` bytes, 64 KiB (kBodyBytesMax in
    # interface/admin-frame/request.hpp).
    FRAME_BODY_BYTES_MAX = 64 * 1024

    def setUp(self):
        """Stands in for the admin's file routes as next4 answers them: self.files holds the card's files by entry,
        self.given the name a download gives an entry where it is not the one the check wants, self.download_post the
        refusal of a POST to an entry that takes no upload, self.frame_refusal the refusal of a body above
        FRAME_BODY_BYTES_MAX, and self.failing_upload the entry whose upload with checks.UPLOAD_MARK gets no answer.
        Every upload is recorded in self.uploads."""
        self.files = self.originals()
        self.given = {}
        self.download_post = (http.HTTPStatus.NOT_FOUND, checks.REASON_NOT_FOUND)
        self.frame_refusal = (http.HTTPStatus.REQUEST_ENTITY_TOO_LARGE, checks.REASON_TOO_LARGE)
        self.failing_upload = None
        self.uploads = []
        names = dict(checks.LISTED_UPLOADS + checks.LISTED_DOWNLOADS)
        takes_upload = dict(checks.LISTED_UPLOADS)

        def refuse(method, path, status, reason):
            raise testloop.Refused(method, path, status, json.dumps({"ok": False, "reason": reason}))

        def exchange(host, path, data=None, method="GET", headers=None, **options):
            if (headers or {}).get("Cookie") != self.COOKIE:
                refuse(method, path, http.HTTPStatus.FORBIDDEN, testloop.REASON_PASSWORD_REQUIRED)
            if data is not None and len(data) > self.FRAME_BODY_BYTES_MAX:
                refuse(method, path, *self.frame_refusal)
            name = path[len(checks.LISTED_FILE_ROUTE_PREFIX):]
            if not path.startswith(checks.LISTED_FILE_ROUTE_PREFIX) or name not in names:
                refuse(method, path, http.HTTPStatus.NOT_FOUND, checks.REASON_NOT_FOUND)
            if method == "GET":
                if name not in self.files:
                    refuse(method, path, http.HTTPStatus.NOT_FOUND, testloop.REASON_FILE_UNAVAILABLE)
                given = self.given.get(name, names[name])
                return self.files[name], {checks.DISPOSITION_FIELD: 'attachment; filename="%s"' % given}
            if name not in takes_upload:
                refuse(method, path, *self.download_post)
            if not data:
                refuse(method, path, http.HTTPStatus.BAD_REQUEST, checks.REASON_UNREADABLE)
            if len(data) > checks.SETTINGS_UPLOAD_BYTES_MAX:
                refuse(method, path, http.HTTPStatus.REQUEST_ENTITY_TOO_LARGE, checks.REASON_TOO_LARGE)
            self.files[name] = data
            return b"{}", {}

        def request(host, path, data=None, method="GET", **options):
            name = path[len(checks.LISTED_FILE_ROUTE_PREFIX):]
            self.uploads.append((name, data))
            if name == self.failing_upload and data.endswith(checks.UPLOAD_MARK):
                raise testloop.NoAnswer("%s %s: no answer" % (method, path))
            return exchange(host, path, data, method, headers={"Cookie": self.COOKIE})[0]

        for name, value in (("exchange", exchange), ("request", request), ("session", lambda host: self.COOKIE),
                            ("status", lambda host: {})):
            patched = unittest.mock.patch.object(testloop, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def originals(self):
        """The card's files as setUp() makes them, by entry."""
        return {name: ("the file of %s" % name).encode() for name, _ in checks.LISTED_UPLOADS + checks.LISTED_DOWNLOADS}

    def failure(self):
        """The message of the check's CheckFailed."""
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_listed_files(PI)
        return str(raised.exception)

    def test_an_admin_that_answers_as_it_should_passes_and_keeps_every_file(self):
        held = checks.check_listed_files(PI)
        self.assertEqual(held, "7 files downloaded under their names, 4 uploaded and put back byte for byte, "
                               "9 names outside the list and 3 uploads of a download refused")
        self.assertEqual(self.files, self.originals())
        self.assertEqual(sorted(name for name, data in self.uploads if data.endswith(checks.UPLOAD_MARK)),
                         sorted(name for name, _ in checks.LISTED_UPLOADS))

    def test_a_download_under_its_path_fails(self):
        self.given["dimension-rom"] = "roms/ND_step1_v43.BIN"
        self.assertEqual(self.failure(), "dimension-rom downloads as roms/ND_step1_v43.BIN, not as ND_step1_v43.BIN")

    def test_a_post_to_a_download_that_the_admin_reads_fails(self):
        self.download_post = (http.HTTPStatus.BAD_REQUEST, checks.REASON_UNREADABLE)
        message = self.failure()
        for name, _ in checks.LISTED_DOWNLOADS:
            self.assertIn("an empty POST /api/file/%s got 400 request.unreadable, not 404 request.not-found" % name,
                          message)

    def test_a_whole_rom_post_refused_without_the_frames_reason_fails(self):
        self.frame_refusal = (http.HTTPStatus.REQUEST_ENTITY_TOO_LARGE, "")
        self.assertIn("POST /api/file/dimension-rom of 131072 bytes got 413 , not 413 request.too-large",
                      self.failure())

    def test_every_file_goes_back_where_an_upload_gets_no_answer(self):
        self.failing_upload = "wifi"
        with self.assertRaises(testloop.NoAnswer):
            checks.check_listed_files(PI)
        self.assertEqual(self.files, self.originals())

    def test_a_file_the_card_does_not_hold_is_named_and_not_made(self):
        del self.files["log-older"]
        del self.files["wifi"]
        held = checks.check_listed_files(PI)
        self.assertTrue(held.endswith("; not on the card: wifi, log-older"), held)
        self.assertNotIn("wifi", self.files)
        self.assertNotIn("wifi", [name for name, _ in self.uploads])

    def test_a_failure_names_no_file_bytes(self):
        self.given = {name: "other" for name in self.files}
        self.download_post = (http.HTTPStatus.BAD_REQUEST, checks.REASON_UNREADABLE)
        self.assertNotIn("the file of", self.failure())


class MachineRomsCheckTest(unittest.TestCase):
    """The machine-roms check changes the machine through the admin, finds the ROM keys gone and the NeXT started again
    as the new machine, puts the Pi's own previous.cfg back and starts the Pi with it."""

    # A previous.cfg with the ROM keys Previous writes, a key that only begins like one in another section, and a
    # Dimension key that is no ROM.
    ORIGINAL = (b"[ROM]\r\nbUseCustomMac = FALSE\r\nszRom030FileName = /roms/Rev_1.0_v41.BIN\r\n"
                b"szRomTurboFileName = /roms/Rev_3.3_v74.BIN\r\n\r\n[System]\r\nszRomLike = 1\r\nnMachineType = 1\r\n"
                b"[Dimension]\r\nbEnabled0 = TRUE\r\nszRomFileName0 = /roms/ND_step1_v43.BIN\r\n")
    # The same file after a machine change that takes the ROM keys out, as the kernel's ForgetRoms() leaves it.
    FORGOTTEN = (b"[ROM]\r\nbUseCustomMac = FALSE\r\n\r\n[System]\r\nszRomLike = 1\r\nnMachineType = 1\r\n"
                 b"[Dimension]\r\nbEnabled0 = TRUE\r\n")

    def setUp(self):
        """Stands in for the admin and the NeXT: self.file is previous.cfg on the card, self.changed what a machine
        change makes of it, self.reason what the change answers, self.failing whether it gets no answer, and
        self.shown whether the NeXT shows its Workspace before the check. Every machine change is recorded in
        self.changes, and every wait, shutdown and restart, with the file on the card at the time, in self.steps."""
        self.file = self.ORIGINAL
        self.changed = self.FORGOTTEN
        self.reason = checks.REASON_MACHINE_RUNNING
        self.failing = False
        self.shown = True
        self.changes = []
        self.steps = []

        def stream(host, who, holds, seconds, failure):
            self.steps.append(("left", self.file))
            return {}

        def step(name):
            """A stand-in that records the step NAME with the file on the card at the time."""
            return lambda *arguments: self.steps.append((name, self.file))

        def request(host, path, data=None, method="GET", **options):
            self.changes.append((path, json.loads(data)))
            if self.failing:
                raise testloop.NoAnswer("%s %s: no answer" % (method, path))
            self.file = self.changed
            return json.dumps({"ok": True, "reason": self.reason}).encode()

        def upload(host, name, data):
            self.file = data

        for module, name, value in (
                (testloop, "request", request), (testloop, "status", lambda host: {}),
                (testloop, "system_state", lambda host: {}), (checks, "workspace_shown", lambda state: self.shown),
                (checks, "wait_on_state_stream", stream), (checks, "wait_for_workspace", step("workspace")),
                (checks, "power_off", step("power-off")), (testloop, "restart", step("restart")),
                (checks, "listed_download", lambda host, name: None if self.file is None else (self.file, "previous.cfg")),
                (checks, "upload", upload)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def failure(self):
        """The message of the check's CheckFailed."""
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_machine_roms(PI, SESSION)
        return str(raised.exception)

    def test_the_rom_keys_are_those_of_their_sections(self):
        self.assertEqual(checks.rom_keys(self.ORIGINAL), ["[ROM] szRom030FileName", "[ROM] szRomTurboFileName",
                                                          "[Dimension] szRomFileName0"])
        self.assertEqual(checks.rom_keys(self.FORGOTTEN), [])

    def test_a_change_that_takes_the_rom_keys_out_starts_the_next_and_the_original_starts_again(self):
        with unittest.mock.patch.object(checks.time, "monotonic", side_effect=[100.0, 160.0]):
            self.assertEqual(checks.check_machine_roms(PI, SESSION),
                             "3 ROM keys before the change to nextcube, none after it, its Workspace 60 s after the "
                             "change, and previous.cfg put back byte for byte and started again")
        self.assertEqual(self.changes, [(checks.MACHINE_ROUTE, {"machine": checks.MACHINE_CHANGE_TARGET})])
        self.assertEqual(self.steps, [("left", self.FORGOTTEN), ("workspace", self.FORGOTTEN),
                                      ("power-off", self.ORIGINAL), ("restart", self.ORIGINAL),
                                      ("workspace", self.ORIGINAL)])
        self.assertEqual(self.file, self.ORIGINAL)

    def test_a_change_that_keeps_a_rom_key_fails_and_the_original_starts_again(self):
        self.changed = self.FORGOTTEN + b"szRomFileName1 = /ND_step1_v43.BIN\r\n"
        self.assertEqual(self.failure(), "previous.cfg still holds [Dimension] szRomFileName1 after the machine change")
        self.assertEqual(self.file, self.ORIGINAL)
        self.assertEqual(self.steps[-2:], [("restart", self.ORIGINAL), ("workspace", self.ORIGINAL)])

    def test_another_answer_fails(self):
        self.reason = "machine.was-already-set"
        self.assertIn("answered machine.was-already-set, not machine.running", self.failure())

    def test_the_file_goes_back_where_the_change_gets_no_answer(self):
        self.failing = True
        self.changed = None
        with self.assertRaises(testloop.NoAnswer):
            checks.check_machine_roms(PI, SESSION)
        self.assertEqual(self.file, self.ORIGINAL)
        self.assertEqual(self.steps, [])

    def test_the_file_goes_back_where_the_next_does_not_start_again(self):
        with unittest.mock.patch.object(checks, "wait_for_workspace", side_effect=checks.CheckFailed("no Workspace")), \
                self.assertRaises(checks.CheckFailed):
            checks.check_machine_roms(PI, SESSION)
        self.assertEqual(self.file, self.ORIGINAL)

    def test_a_next_away_from_its_workspace_changes_nothing(self):
        self.shown = False
        self.assertEqual(self.failure(), "the Workspace is not on the screen")
        self.assertEqual(self.changes, [])

    def test_a_file_without_rom_keys_changes_nothing(self):
        self.file = self.FORGOTTEN
        self.assertEqual(self.failure(), "previous.cfg holds no ROM keys before the machine change")
        self.assertEqual(self.changes, [])


class AdminClientTest(unittest.TestCase):
    """The admin-client check starts the Pi again, removes its password, runs client_test.py with the claim code, and
    gives the shared test password back, also where a step failed."""

    # The shared test password the stand-in admin starts with (testloop.admin_password()).
    SHARED = "the shared test password"
    # The claim code the stand-in admin shows while it has no password.
    CODE = "4711-0815"
    # A line of client_test.py's output for a case that held and for one that failed.
    HELD_LINE = "ok   a claim with the code sets the first password"
    FAILED_LINE = "FAIL a wrong password is refused: 200 instead of 403"

    def setUp(self):
        """Stands in for the admin as next4 answers the check: self.password is its password, None where it has none,
        self.locked how many sign-ins it still refuses as too many attempts, and self.client what the stand-in
        client_test.py does, which by default claims the Pi, changes the password to client_test.SECOND_PASSWORD,
        prints self.lines and returns self.failures. Every start, removal, claim and wait for the Workspace is
        recorded in self.calls."""
        self.password = self.SHARED
        self.locked = 0
        self.lines = [self.HELD_LINE, "ok   1000 requests in 31.2 s, 0 failed"]
        self.failures = 0
        self.failing_removal = False
        self.calls = []
        self.client = self.claiming_client
        # checks.run_client_test() as checks.py defines it, before the stand-in below replaces it.
        self.run_client_test = checks.run_client_test

        def request(host, path, data=None, method="GET", **options):
            self.calls.append((method, path))
            if self.failing_removal:
                raise testloop.NoAnswer("%s %s: no answer" % (method, path))
            self.password = None
            return b'{"ok":true}'

        def claim_code(host):
            if self.password is not None:
                raise testloop.Refused("GET", testloop.CLAIM_CODE_ROUTE, http.HTTPStatus.NOT_FOUND,
                                       '{"ok":false,"reason":"test.no-claim-code"}')
            return self.CODE

        def sign_in(host, password):
            if self.locked:
                self.locked -= 1
                raise testloop.Refused("POST", "/api/session", http.HTTPStatus.TOO_MANY_REQUESTS,
                                       '{"ok":false,"reason":"%s"}' % testloop.REASON_TOO_MANY_ATTEMPTS)
            if password != self.password:
                raise testloop.Refused("POST", "/api/session", http.HTTPStatus.FORBIDDEN,
                                       '{"ok":false,"reason":"%s"}' % testloop.REASON_PASSWORD_REFUSED)
            return "prvsly_session=%s" % password

        def claim(host):
            self.calls.append(("claim",))
            self.password = self.SHARED
            return True

        def choose(host, cookie, password):
            self.password = password

        for module, name, value in (
                (testloop, "request", request), (testloop, "claim_code", claim_code),
                (testloop, "sign_in", sign_in), (testloop, "claim", claim), (testloop, "choose_password", choose),
                (testloop, "claimed", lambda host: self.password is not None),
                (testloop, "admin_password", lambda: self.SHARED),
                (testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                (checks, "restart_pi", lambda host, who, commit, quiet: self.calls.append(("start", commit))),
                (checks, "wait_for_workspace", lambda host, who: self.calls.append(("workspace",))),
                (checks, "run_client_test", lambda host, code, output: self.client(code, output)),
                (checks, "lease_kept", lambda host, who: contextlib.nullcontext()),
                (checks, "note", lambda text: None),
                (checks, "LOCKOUT_POLL_SECONDS", 0)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)
        for kept in (testloop.SESSIONS, testloop.PASSWORDS):
            patched = unittest.mock.patch.dict(kept)
            patched.start()
            self.addCleanup(patched.stop)

    def claiming_client(self, code, output):
        """The stand-in client_test.py: claims the Pi with CODE, ends on its second password, writes self.lines to the
        file OUTPUT, and returns self.failures."""
        self.calls.append(("client", code))
        self.password = checks.client_test.SECOND_PASSWORD
        with open(output, "w", encoding="utf-8") as kept:
            kept.write("".join(line + "\n" for line in self.lines))
        return self.failures

    def failure(self):
        """The message of the check's CheckFailed."""
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.check_admin_client(PI, SESSION)
        return str(raised.exception)

    def test_the_client_runs_with_the_code_of_a_start_before_the_removal_and_the_shared_password_goes_back(self):
        held = checks.check_admin_client(PI, SESSION)
        self.assertEqual(self.calls, [("start", KERNEL_COMMIT), ("POST", checks.REMOVE_PASSWORD_ROUTE),
                                      ("client", self.CODE), ("workspace",)])
        self.assertTrue(held.startswith("client_test.py held 2 lines, its cases and 1000 requests, in "), held)
        self.assertIn("the shared password signs in to next4 again", held)
        self.assertEqual(self.password, self.SHARED)
        self.assertEqual(testloop.SESSIONS[PI], "prvsly_session=%s" % self.SHARED)

    def test_the_output_is_deleted_where_everything_held(self):
        outputs = []
        client = self.client
        self.client = lambda code, output: outputs.append(output) or client(code, output)
        checks.check_admin_client(PI, SESSION)
        self.assertFalse(os.path.exists(os.path.dirname(outputs[0])))

    def test_a_failure_of_the_client_is_quoted_and_its_output_kept(self):
        self.lines = [self.HELD_LINE, self.FAILED_LINE]
        self.failures = 1
        message = self.failure()
        self.assertIn("client_test.py counted 1 failure(s): %s; its output is in " % self.FAILED_LINE, message)
        output = message.split("its output is in ")[1].split(";")[0]
        self.addCleanup(shutil.rmtree, os.path.dirname(output))
        self.assertTrue(os.path.exists(output))
        self.assertEqual(self.password, self.SHARED)
        self.assertEqual(self.calls[-1], ("workspace",))

    def test_the_shared_password_signs_in_after_the_lockout_ends(self):
        self.locked = 3
        held = checks.check_admin_client(PI, SESSION)
        self.assertIn("the shared password signs in to next4 again", held)
        self.assertEqual(self.password, self.SHARED)
        self.assertEqual(self.locked, 0)

    def test_a_lockout_past_its_deadline_is_raised(self):
        self.locked = 1
        with unittest.mock.patch.object(checks, "LOCKOUT_SECONDS", -checks.LOCKOUT_SLACK_SECONDS), \
                self.assertRaises(testloop.Refused) as raised:
            checks.sign_in_with_one_of(PI, (self.SHARED,))
        self.assertEqual(raised.exception.reason, testloop.REASON_TOO_MANY_ATTEMPTS)

    def test_a_pi_that_takes_none_of_the_passwords_fails(self):
        self.password = "somebody else's password"
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.sign_in_with_one_of(PI, (self.SHARED, checks.client_test.SECOND_PASSWORD))
        self.assertEqual(str(raised.exception), "the admin of next4 takes none of the 2 passwords it may have")

    def test_a_removal_without_an_answer_keeps_the_shared_password(self):
        self.failing_removal = True
        message = self.failure()
        self.assertIn("no answer; the shared password signs in to next4 again", message)
        self.assertEqual(self.password, self.SHARED)
        self.assertNotIn(("client", self.CODE), self.calls)

    def test_a_pi_left_without_a_password_is_claimed_with_the_shared_one(self):
        def silent(code, output):
            raise testloop.NoAnswer("GET /api/session: no answer")

        self.client = silent
        self.assertIn("no answer; the shared password claimed next4 again", self.failure())
        self.assertEqual(self.password, self.SHARED)
        self.assertEqual(self.calls[-1], ("claim",))

    def test_a_fault_of_the_check_itself_still_gives_the_shared_password_back(self):
        def broken(code, output):
            self.password = checks.client_test.PASSWORD
            raise OSError("no room for the output")

        self.client = broken
        with self.assertRaises(OSError):
            checks.check_admin_client(PI, SESSION)
        self.assertEqual(self.password, self.SHARED)

    def test_the_client_is_called_with_the_code_the_operations_and_the_requests(self):
        seen = []

        def run(command, **options):
            seen.append(command)
            return unittest.mock.Mock(returncode=2)

        with tempfile.TemporaryDirectory() as folder, \
                unittest.mock.patch.object(testloop, "answering", lambda host: "10.0.0.31:8810"), \
                unittest.mock.patch.object(checks.subprocess, "run", run):
            self.assertEqual(self.run_client_test(PI, self.CODE, os.path.join(folder, "out.txt")), 2)
        self.assertEqual(seen[0][1:], [checks.client_test.__file__, "--base", "http://10.0.0.31:8810", "--claim-code",
                                       self.CODE, "--operate", "--requests", "1000", "--interface"])

    def test_a_client_that_runs_too_long_fails(self):
        def run(command, **options):
            raise checks.subprocess.TimeoutExpired(command, options["timeout"])

        with tempfile.TemporaryDirectory() as folder, \
                unittest.mock.patch.object(testloop, "answering", lambda host: "10.0.0.31:8810"), \
                unittest.mock.patch.object(checks.subprocess, "run", run), \
                self.assertRaises(checks.CheckFailed) as raised:
            self.run_client_test(PI, self.CODE, os.path.join(folder, "out.txt"))
        self.assertIn("client_test.py ran longer than %d s against next4" % checks.CLIENT_SECONDS, str(raised.exception))

    def test_the_admin_client_check_runs_only_where_it_is_named_and_before_the_scheduler(self):
        self.assertNotIn("admin-client", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "admin-client", "system-fetch"]),
                         ["system-fetch", "admin-client", "scheduler"])
        self.assertIs(checks.SESSION_CHECKS["admin-client"], checks.check_admin_client)


class CommandTest(unittest.TestCase):
    """The command line chooses the checks, and nothing reaches a Pi without a session."""

    def test_no_check_named_runs_the_default_ones(self):
        self.assertEqual(checks.chosen_checks([]), list(checks.DEFAULT_CHECKS))

    def test_named_checks_run_in_their_order(self):
        self.assertEqual(checks.chosen_checks(["restart", "cores"]), ["cores", "restart"])

    def test_the_scheduler_check_runs_by_default_and_after_every_other(self):
        self.assertIn("scheduler", checks.DEFAULT_CHECKS)
        self.assertEqual(checks.chosen_checks(["scheduler", "restart", "cores"])[-1], "scheduler")

    def test_the_network_check_runs_only_where_it_is_named_and_first(self):
        self.assertEqual(checks.chosen_checks(["scheduler", "network", "cores"]), ["network", "cores", "scheduler"])
        self.assertNotIn("network", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks([]), ["cores", "menu", "info-lamps", "drag", "load", "window", "scheduler"])

    def test_the_tone_check_runs_only_where_it_is_named(self):
        self.assertNotIn("tone", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "tone", "menu"]), ["menu", "tone", "scheduler"])
        self.assertIs(checks.CHECKS["tone"], checks.check_tone)

    def test_the_listed_files_check_runs_only_where_it_is_named_and_after_the_window_check(self):
        self.assertNotIn("listed-files", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "listed-files", "window"]),
                         ["window", "listed-files", "scheduler"])
        self.assertIs(checks.CHECKS["listed-files"], checks.check_listed_files)

    def test_the_machine_roms_check_runs_only_where_it_is_named_and_after_the_listed_files_check(self):
        self.assertNotIn("machine-roms", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["machine-roms", "listed-files"]), ["listed-files", "machine-roms"])
        self.assertIs(checks.SESSION_CHECKS["machine-roms"], checks.check_machine_roms)
        self.assertNotIn("machine-roms", checks.CHECKS)

    def test_the_admin_password_check_runs_only_where_it_is_named_and_needs_no_quiet_nextstep(self):
        self.assertNotIn("admin-password", checks.chosen_checks([]))
        self.assertEqual(checks.chosen_checks(["scheduler", "admin-password", "tone"]),
                         ["tone", "admin-password", "scheduler"])
        self.assertIs(checks.CHECKS["admin-password"], checks.check_admin_password)
        self.assertNotIn("admin-password", checks.QUIET_CHECKS)

    def test_the_checks_that_need_the_session_are_given_it(self):
        self.assertNotIn("arm-boost", checks.chosen_checks([]))
        for name in ("restart", "address", "arm-boost"):
            seen = []
            with self.subTest(check=name), unittest.mock.patch.object(checks, "extend_lease"), \
                    unittest.mock.patch.dict(checks.SESSION_CHECKS, {name: lambda host, who: seen.append((host, who)) or "ok"}):
                self.assertEqual(checks.run_check(PI, SESSION, name), (True, "ok"))
            self.assertEqual(seen, [(PI, SESSION)])

    def test_an_unknown_check_is_refused(self):
        self.assertIsNone(checks.chosen_checks(["cores", "speed"]))

    def test_a_wrong_command_line_prints_the_usage(self):
        with unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main([]), checks.EXIT_USAGE)
            self.assertEqual(checks.main(["next4", "speed", "--who", "me"]), checks.EXIT_USAGE)

    def test_without_a_session_nothing_is_sent(self):
        with unittest.mock.patch.object(testloop, "exchange") as sent, unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main(["next4", "cores"]), testloop.EXIT_NO_WHO)
            self.assertEqual(checks.main(["next4", checks.KERNEL_OPTION, LOADED_KERNEL]), testloop.EXIT_NO_WHO)
        sent.assert_not_called()

    def test_the_kernel_option_is_taken_wherever_it_stands(self):
        self.assertEqual(checks.take_kernel(["next4", "cores"]), (["next4", "cores"], None))
        self.assertEqual(checks.take_kernel(["next4", checks.KERNEL_OPTION, LOADED_KERNEL, "cores", "load"]),
                         (["next4", "cores", "load"], LOADED_KERNEL))
        self.assertEqual(checks.take_kernel(["next4", "drag", checks.KERNEL_OPTION, LOADED_KERNEL]),
                         (["next4", "drag"], LOADED_KERNEL))

    def test_a_kernel_option_without_its_file_or_given_twice_is_refused(self):
        for arguments in (["next4", checks.KERNEL_OPTION],
                          ["next4", checks.KERNEL_OPTION, testloop.WHO_OPTION],
                          ["next4", checks.KERNEL_OPTION, LOADED_KERNEL, checks.KERNEL_OPTION, LOADED_KERNEL]):
            with self.subTest(arguments=arguments):
                self.assertIsNone(checks.take_kernel(arguments))
        with unittest.mock.patch.object(testloop, "exchange") as sent, unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main(["next4", checks.KERNEL_OPTION, testloop.WHO_OPTION, "me"]), checks.EXIT_USAGE)
        sent.assert_not_called()

    def test_the_starts_option_takes_a_whole_number_of_at_least_one_wherever_it_stands(self):
        self.assertEqual(checks.take_starts(["next4", checks.STARTS_OPTION, "30", "network"]),
                         (["next4", "network"], 30))
        self.assertEqual(checks.take_starts(["next4", "network", checks.STARTS_OPTION, "2"]),
                         (["next4", "network"], 2))
        self.assertEqual(checks.take_starts(["next4", "network"]), (["next4", "network"], None))
        for arguments in (["next4", checks.STARTS_OPTION],
                          ["next4", checks.STARTS_OPTION, "2", checks.STARTS_OPTION, "2"],
                          *(["next4", checks.STARTS_OPTION, count] for count in ("0", "-3", "x", "3.5", "²"))):
            with self.subTest(arguments=arguments):
                self.assertIsNone(checks.take_starts(arguments))
        with unittest.mock.patch.object(testloop, "exchange") as sent, unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main(["next4", checks.STARTS_OPTION, "0", testloop.WHO_OPTION, "me"]),
                             checks.EXIT_USAGE)
        sent.assert_not_called()


# previous.cfg's [Ethernet] section as Previous writes it, with the NeXT's Ethernet connected and not, between two other
# sections, as the terminal check reads and turns its one switch line.
ETHERNET_ON_CONFIG = b"[Floppy]\nbDriveConnected = TRUE\n\n[Ethernet]\nbEthernetConnected = TRUE\nbTwistedPair = FALSE\n"
ETHERNET_OFF_CONFIG = b"[Floppy]\nbDriveConnected = TRUE\n\n[Ethernet]\nbEthernetConnected = FALSE\nbTwistedPair = FALSE\n"


class EthernetLineTest(unittest.TestCase):
    """The terminal check reads and turns previous.cfg's one Ethernet switch line, and leaves every other byte alone."""

    def test_the_one_line_says_whether_ethernet_is_connected_in_any_case(self):
        self.assertTrue(checks.ethernet_connected(ETHERNET_ON_CONFIG))
        self.assertFalse(checks.ethernet_connected(ETHERNET_OFF_CONFIG))
        self.assertTrue(checks.ethernet_connected(b"[Ethernet]\nbEthernetConnected = true\n"))

    def test_no_line_or_two_fail(self):
        for text in (b"[Ethernet]\nbTwistedPair = FALSE\n", ETHERNET_ON_CONFIG + ETHERNET_OFF_CONFIG,
                     b"[Ethernet]\n#bEthernetConnected = TRUE\n"):
            with self.subTest(text=text), self.assertRaises(checks.CheckFailed):
                checks.ethernet_connected(text)
        with self.assertRaises(checks.CheckFailed):
            checks.with_ethernet(b"[Ethernet]\n", True)

    def test_turning_the_line_changes_only_the_line(self):
        self.assertEqual(checks.with_ethernet(ETHERNET_ON_CONFIG, False), ETHERNET_OFF_CONFIG)
        self.assertEqual(checks.with_ethernet(ETHERNET_OFF_CONFIG, True), ETHERNET_ON_CONFIG)
        self.assertEqual(checks.with_ethernet(ETHERNET_ON_CONFIG, True), ETHERNET_ON_CONFIG)


class FakeTerminal:
    """A Terminal as terminal_client.TerminalSession offers it, with what the check sends noted in SENT and RESIZES.
    Every wait_for() finds its text, unless it is MISSING, where it raises terminal_client.TerminalFault; logout
    closes the session with CODE and has ON_LOGOUT called. CLOSED says whether close() was called."""

    def __init__(self, code, on_logout, missing=None):
        self.code = code
        self.on_logout = on_logout
        self.missing = missing
        self.sent = []
        self.resizes = []
        self.greeting = None
        self.closed = False

    def greet(self, login, rows, columns):
        """TerminalSession.greet(): notes LOGIN, ROWS and COLUMNS in GREETING."""
        self.greeting = (login, rows, columns)

    def resize(self, rows, columns):
        """TerminalSession.resize(): notes ROWS and COLUMNS in RESIZES."""
        self.resizes.append((rows, columns))

    def keys(self, typed):
        """TerminalSession.keys(): notes TYPED in SENT, and calls ON_LOGOUT where it is TERMINAL_LOGOUT."""
        self.sent.append(typed)
        if typed == checks.TERMINAL_LOGOUT:
            self.on_logout()

    def wait_for(self, text, seconds):
        """TerminalSession.wait_for(): TEXT comes at once, unless it is MISSING."""
        if text == self.missing:
            raise terminal_client.TerminalFault("%r did not come" % text)
        return text

    def wait_for_close(self, seconds):
        """TerminalSession.wait_for_close(): the admin closes with CODE."""
        return self.code

    def close(self):
        """TerminalSession.close(): sets CLOSED."""
        self.closed = True


class TerminalHeldTest(unittest.TestCase):
    """With Ethernet on, the terminal check has the admin offer the Terminal, refuse another page's and a second one,
    sign in, run a command, report the size before and after a resize, close with 1001 on logout and log the end; with
    it off, it must offer none. The admin is played by stand-ins: OFFERED is what its status says, a Terminal from
    FOREIGN_ORIGIN is refused with FOREIGN, a further one from its own page with SECOND, and the log holds ENDED lines
    of the end."""

    def setUp(self):
        self.offered = True
        self.foreign = checks.REASON_ANOTHER_ORIGIN
        self.second = checks.REASON_TOO_MANY_STREAMS
        self.ended = 0
        self.session = FakeTerminal(checks.TERMINAL_CLOSE_GOING_AWAY, self.logged_out)
        for module, name, value in ((checks, "terminal_offered", lambda host: self.offered),
                                    (checks, "terminal_refusal", self.refusal),
                                    (checks, "terminal_opened", lambda host, origin=None: self.session),
                                    (testloop, "log_since_start", self.log),
                                    (checks, "TERMINAL_LOG_SECONDS", 0)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def logged_out(self):
        """The admin logs the end once the NeXT closed its end, which logout does."""
        self.ended += 1

    def refusal(self, host, origin=None):
        """checks.terminal_refusal(): FOREIGN for another page, SECOND for the admin's own."""
        return self.foreign if origin == checks.FOREIGN_ORIGIN else self.second

    def log(self, host):
        """testloop.log_since_start(): a line of another session's end, and ENDED lines of the ends since."""
        line = "10.0.0.2 " + checks.TERMINAL_ENDED_LINE % checks.TERMINAL_CLOSE_GOING_AWAY + "\n"
        return log_text(OTHER_LINE) + line * (1 + self.ended)

    def test_the_terminal_signs_in_runs_a_command_reports_both_sizes_and_closes(self):
        text = checks.terminal_held(PI)
        self.assertIn("closed with 1001 on logout", text)
        self.assertEqual(self.session.greeting, (checks.TERMINAL_LOGIN, checks.TERMINAL_ROWS, checks.TERMINAL_COLUMNS))
        self.assertEqual(self.session.resizes, [(checks.TERMINAL_RESIZED_ROWS, checks.TERMINAL_RESIZED_COLUMNS)])
        echo, *rest = self.session.sent
        self.assertRegex(echo, rb'^echo "prvsly"-terminal-[0-9a-f]{8}\r$')
        self.assertEqual(rest, [checks.TERMINAL_SIZE_COMMAND, checks.TERMINAL_SIZE_COMMAND, checks.TERMINAL_LOGOUT])
        self.assertTrue(self.session.closed)

    def test_each_refusal_that_does_not_come_fails(self):
        for name, value in (("offered", False), ("offered", None), ("foreign", None), ("second", None),
                            ("second", checks.REASON_NOT_FOUND)):
            with self.subTest(name=name, value=value):
                self.setUp()
                setattr(self, name, value)
                with self.assertRaises(checks.CheckFailed):
                    checks.terminal_held(PI)

    def test_a_second_terminal_accepted_fails_with_the_first_closed(self):
        self.second = None
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.terminal_held(PI)
        self.assertIn("a second Terminal was accepted", str(raised.exception))
        self.assertTrue(self.session.closed)

    def test_a_size_that_does_not_follow_the_resize_fails_with_the_session_closed(self):
        self.session.missing = checks.TERMINAL_SIZE_ANSWER % (checks.TERMINAL_RESIZED_ROWS,
                                                              checks.TERMINAL_RESIZED_COLUMNS)
        with self.assertRaises(terminal_client.TerminalFault):
            checks.terminal_held(PI)
        self.assertTrue(self.session.closed)

    def test_logout_closing_otherwise_fails(self):
        self.session.code = 1000
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.terminal_held(PI)
        self.assertIn("rather than 1001", str(raised.exception))

    def test_an_end_the_log_does_not_name_fails(self):
        self.session.on_logout = lambda: None
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.terminal_held(PI)
        self.assertIn("terminal ended 1001", str(raised.exception))

    def test_without_ethernet_the_admin_offers_none_and_refuses_one(self):
        self.offered = False
        self.second = checks.REASON_NOT_FOUND
        self.assertIn(checks.REASON_NOT_FOUND, checks.no_terminal(PI))
        for name, value in (("offered", True), ("offered", None), ("second", None),
                            ("second", checks.REASON_TOO_MANY_STREAMS)):
            with self.subTest(name=name, value=value):
                self.offered, self.second = False, checks.REASON_NOT_FOUND
                setattr(self, name, value)
                with self.assertRaises(checks.CheckFailed):
                    checks.no_terminal(PI)


class TerminalRefusalTest(unittest.TestCase):
    """A Terminal's refusal is the reason the admin's body names, and a Terminal it accepts is closed at once."""

    def test_the_refusal_is_the_reason_the_admin_names_and_an_accepted_terminal_is_closed(self):
        session = FakeTerminal(checks.TERMINAL_CLOSE_GOING_AWAY, lambda: None)

        def refused(host, origin=None):
            raise testloop.Refused("GET", terminal_client.TERMINAL_PATH, 403,
                                   json.dumps({"reason": checks.REASON_ANOTHER_ORIGIN}))

        with unittest.mock.patch.object(checks, "terminal_opened", refused):
            self.assertEqual(checks.terminal_refusal(PI, checks.FOREIGN_ORIGIN), checks.REASON_ANOTHER_ORIGIN)
        with unittest.mock.patch.object(checks, "terminal_opened", lambda host, origin=None: session):
            self.assertIsNone(checks.terminal_refusal(PI))
        self.assertTrue(session.closed)


# The session testloop.another_session() hands out in TerminalSignedOutTest, as a Cookie header.
ANOTHER_COOKIE = "prvsly_session=another"


class TerminalSignedOutTest(unittest.TestCase):
    """A sign-out has to close the Terminal its own session opened with 1008 in time. The admin is played by stand-ins:
    testloop.another_session() hands out ANOTHER_COOKIE, the Terminal opened with it is SESSION, which closes with CODE
    only once testloop.sign_out() noted a cookie in SIGNED_OUT and never where STAYS_OPEN, and OPENED_WITH notes the
    cookies Terminals opened with."""

    def setUp(self):
        self.signed_out = []
        self.opened_with = []
        self.code = checks.TERMINAL_CLOSE_POLICY
        self.stays_open = False
        self.session = FakeTerminal(self.code, lambda: None)
        self.session.wait_for_close = self.closes
        for module, name, value in ((testloop, "another_session", lambda host: ANOTHER_COOKIE),
                                    (testloop, "sign_out", lambda host, cookie: self.signed_out.append(cookie)),
                                    (checks, "terminal_opened", self.opened)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def opened(self, host, origin=None, cookie=None):
        """checks.terminal_opened(): notes COOKIE in OPENED_WITH and returns SESSION."""
        self.opened_with.append(cookie)
        return self.session

    def closes(self, seconds):
        """TerminalSession.wait_for_close(): CODE once a session signed out, and no answer before or where STAYS_OPEN."""
        if self.stays_open or not self.signed_out:
            raise testloop.NoAnswer("the Terminal sent nothing more in time")
        return self.code

    def test_the_sign_out_of_its_own_session_closes_the_terminal(self):
        text = checks.terminal_signed_out(PI)
        self.assertIn("closed its Terminal with 1008", text)
        self.assertEqual(self.opened_with, [ANOTHER_COOKIE])
        self.assertEqual(self.signed_out, [ANOTHER_COOKIE])
        self.assertEqual(self.session.greeting, (checks.TERMINAL_LOGIN, checks.TERMINAL_ROWS, checks.TERMINAL_COLUMNS))
        self.assertTrue(self.session.closed)

    def test_another_code_fails(self):
        self.code = checks.TERMINAL_CLOSE_GOING_AWAY
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.terminal_signed_out(PI)
        self.assertIn("rather than 1008", str(raised.exception))

    def test_a_terminal_that_stays_open_fails_with_the_session_closed(self):
        self.stays_open = True
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.terminal_signed_out(PI)
        self.assertIn("stayed open", str(raised.exception))
        self.assertTrue(self.session.closed)


class TerminalStateTest(unittest.TestCase):
    """With Ethernet on, the Terminal is checked to hold and then to end with a sign-out; with it off, to be absent."""

    def test_each_state_runs_its_checks(self):
        for module, name, value in ((checks, "terminal_held", lambda host: "held"),
                                    (checks, "terminal_signed_out", lambda host: "signed out"),
                                    (checks, "no_terminal", lambda host: "none")):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)
        self.assertEqual(checks.terminal_state(PI, True), "held; signed out")
        self.assertEqual(checks.terminal_state(PI, False), "none")


class TerminalCheckTest(unittest.TestCase):
    """The terminal check checks the Terminal with previous.cfg's Ethernet as it is and then turned, and starts the Pi
    with the file it had afterwards, also where a step failed. The Pi is played by stand-ins: CONFIG is previous.cfg,
    a start with a file (checks.config_started()) puts it there, and each state's check notes the switch in STATES."""

    def setUp(self):
        self.config = ETHERNET_ON_CONFIG
        self.started = []
        self.states = []
        self.failing = None
        for module, name, value in ((testloop, "status", lambda host: {"commit": KERNEL_COMMIT}),
                                    (checks, "wait_for_workspace", lambda host, who: None),
                                    (testloop, "request", lambda host, path: self.config),
                                    (checks, "config_started", self.start),
                                    (checks, "terminal_state", self.state),
                                    (checks, "note", lambda text: None)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def start(self, host, who, commit, config):
        """checks.config_started(): the Pi runs COMMIT with CONFIG."""
        self.assertEqual(commit, KERNEL_COMMIT)
        self.started.append(config)
        self.config = config

    def state(self, host, connected):
        """checks.terminal_state(): notes CONNECTED, which has to be what previous.cfg says, and fails where FAILING."""
        self.assertEqual(connected, checks.ethernet_connected(self.config))
        self.states.append(connected)
        if connected == self.failing:
            raise checks.CheckFailed("the Terminal did not hold")
        return "held %s" % connected

    def test_both_states_are_checked_and_previous_cfg_ends_as_it_was(self):
        for original, states in ((ETHERNET_ON_CONFIG, [True, False]), (ETHERNET_OFF_CONFIG, [False, True])):
            with self.subTest(states=states):
                self.setUp()
                self.config = original
                text = checks.check_terminal(PI, SESSION)
                self.assertEqual(text, "held %s; held %s" % tuple(states))
                self.assertEqual(self.states, states)
                self.assertEqual(self.started, [checks.with_ethernet(original, states[1]), original])

    def test_a_turned_state_that_fails_puts_previous_cfg_back(self):
        self.failing = False
        with self.assertRaises(checks.CheckFailed):
            checks.check_terminal(PI, SESSION)
        self.assertEqual(self.started, [ETHERNET_OFF_CONFIG, ETHERNET_ON_CONFIG])

    def test_a_first_state_that_fails_changes_nothing(self):
        self.failing = True
        with self.assertRaises(checks.CheckFailed):
            checks.check_terminal(PI, SESSION)
        self.assertEqual(self.started, [])

    def test_a_previous_cfg_that_reads_back_otherwise_fails(self):
        def start(host, who, commit, config):
            self.config = config + b"\n"

        with unittest.mock.patch.object(checks, "config_started", start), \
                self.assertRaises(checks.CheckFailed) as raised:
            checks.check_terminal(PI, SESSION)
        self.assertIn("reads back otherwise", str(raised.exception))


if __name__ == "__main__":
    unittest.main()

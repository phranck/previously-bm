#!/usr/bin/env python3
"""Tests of checks.py's logic that needs no Pi: reading the stream, working
out the speed from two readings of the structured state, waiting for the F12
menu and for the NeXT to run in that state, shutting NeXTSTEP down from its
Power panel, switching the NeXT on, putting a kernel on the Pi with --kernel,
finding the title bar, the pointer and the drag, counting the pixels in
which two pictures differ with ImageMagick, reading the TCP faults from the
log the tcp check's load wrote, and reading the window a connection's peer
offers, from a listener on this Mac where its sockets give
TCP_CONNECTION_INFO.

    python3 tests/pi/checks_test.py

The Pi is played by stand-ins for testloop's requests, as the admin answers
them. The tests of the pictures need ImageMagick's magick on the PATH and are
skipped where it is not. Only Python's standard library is needed besides
(docs/adr/0008).
"""

import collections
import contextlib
import io
import itertools
import json
import math
import os
import shutil
import socket
import tempfile
import time
import unittest
import unittest.mock

import checks
import screens
import tcp_load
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
# The kernel's file the Pi 4 loads, and one it does not, as a scratch series named one.
LOADED_KERNEL = "previously-pi4.img"
UNLOADED_KERNEL = "div2.img"
# The banner of a committed build, and the commit it names (kernel_build.BANNER).
KERNEL_COMMIT = "abc1234"
KERNEL_BANNER = "Previously 0.2.0 (%s, Previous r1858)" % KERNEL_COMMIT
# The banner of a build of uncommitted changes from the same commit (version.DIRTY_SUFFIX).
DIRTY_KERNEL_BANNER = "Previously 0.2.0 (%s-dirty, Previous r1858)" % KERNEL_COMMIT
# The seconds a stand-in switch_on() reports until the Workspace.
SWITCH_ON_SECONDS = 42
# A bound for the kernel's upload below any time it can take, so even the stand-in's instant upload is too slow: `-1`.
EVERY_UPLOAD_IS_SLOW = -1
# The asks of the status after Return until the stand-in NeXT of PowerOffTest no longer runs: `2`, so the wait has to
# ask again after a NeXT that still runs.
ASKS_UNTIL_OFF = 2

# The address the stand-in Pi of TcpTest answers at, and the name of the phase its load reports.
PI_ADDRESS = ("192.168.178.44", 80)
TCP_PHASE = "reset handshakes"
# The stand-in Pi's log before the load, and the lines the load may add to it: a fault of a connection's state, as
# UnexpectedState() in Circle's lib/net/tcpconnection.cpp writes it, and one of a handle, as GetConnection() in
# lib/net/transportlayer.cpp writes it.
LOG_BEFORE = "00:00:01.00 net: Link is Up\n00:00:03.00 dhcp: IP address is 192.168.178.44\n"
TCP_FAULT_LINE = "00:01:12.40 tcp: Unexpected state 3 at line 1406\n"
HANDLE_FAULT_LINE = "00:01:12.41 transport: Handle 7 names no connection in use (caller 0x80412c)\n"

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


def next_state(running=True, dialog=testloop.NO_DIALOG, menu=False):
    """A structured state in which the NeXT runs where RUNNING, waits in DIALOG and shows the F12 menu where MENU."""
    return {testloop.PREVIOUS_MEMBER: {testloop.RUNNING_MEMBER: running, testloop.STARTS_MEMBER: STARTS,
                                       testloop.DIALOG_MEMBER: dialog},
            checks.SPEED_MEMBER: None, checks.MENU_MEMBER: menu}


# The state of a NeXT that is switched off.
SWITCHED_OFF = next_state(running=False, dialog=testloop.SWITCHED_OFF_DIALOG)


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

    def count(self, path):
        """How often PATH was asked."""
        return self.sent.count(path)


class QuickWaits(unittest.TestCase):
    """Shortens checks' waits for the state for a test, and puts them back after."""

    def setUp(self):
        for module, name, value in ((testloop, "STATUS_POLL_SECONDS", QUICK_POLL_SECONDS),
                                    (checks, "OFF_STATE_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "RUN_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "QUIET_POLL_SECONDS", QUICK_POLL_SECONDS),
                                    (checks, "QUIET_WAIT_SECONDS", QUICK_SECONDS)):
            quick = unittest.mock.patch.object(module, name, value)
            quick.start()
            self.addCleanup(quick.stop)

    def admin(self, states, action=None):
        """Has testloop.request() answered by a StandInAdmin of STATES and ACTION for the rest of the test, and returns
        it."""
        stand_in = StandInAdmin(states, action)
        patched = unittest.mock.patch.object(testloop, "request", stand_in)
        patched.start()
        self.addCleanup(patched.stop)
        return stand_in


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


class MenuTest(QuickWaits):
    """The menu check presses F12 once each way and asks the state whether the menu shows."""

    def test_the_wait_ends_once_the_state_says_the_menu_shows(self):
        admin = self.admin([next_state(), next_state(), next_state(menu=True)])
        checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertEqual(admin.sent, [testloop.SYSTEM_STATE_ROUTE] * 3)

    def test_a_menu_that_does_not_show_fails_at_the_deadline(self):
        self.admin([next_state()])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not show", str(raised.exception))

    def test_a_state_that_does_not_say_fails_at_once(self):
        without = next_state()
        del without[checks.MENU_MEMBER]
        admin = self.admin([without])
        with self.assertRaises(checks.CheckFailed):
            checks.wait_for_menu(PI, True, QUICK_SECONDS)
        self.assertEqual(admin.sent, [testloop.SYSTEM_STATE_ROUTE])

    def test_the_check_opens_and_closes_the_menu_with_one_f12_each(self):
        self.admin([next_state(), next_state(menu=True), next_state(menu=False)])
        with unittest.mock.patch.object(testloop, "key") as pressed, \
                unittest.mock.patch.object(checks, "read_cores", return_value=[0.0, 100.0]):
            text = checks.check_menu(PI)
        self.assertEqual([call.args[1] for call in pressed.call_args_list], [testloop.USAGE_F12] * 2)
        self.assertEqual(text, "open: cores 0.0 100.0; closed: cores 0.0 100.0")

    def test_the_check_presses_nothing_where_the_next_does_not_run_in_nextstep(self):
        for state in (next_state(menu=True), SWITCHED_OFF):
            self.admin([state])
            with self.subTest(state=state), unittest.mock.patch.object(testloop, "key") as pressed:
                with self.assertRaises(checks.CheckFailed):
                    checks.check_menu(PI)
                pressed.assert_not_called()


class SwitchOnTest(QuickWaits):
    """The NeXT is switched on with restart_next once the state says it is off, and has to run before the Workspace
    is waited for."""

    def setUp(self):
        super().setUp()
        patched = unittest.mock.patch.object(testloop, "wait_for_screen", return_value=b"workspace")
        self.workspace = patched.start()
        self.addCleanup(patched.stop)

    def test_the_request_is_sent_once_and_a_running_next_goes_on_to_the_workspace(self):
        admin = self.admin([SWITCHED_OFF, SWITCHED_OFF, next_state()])
        checks.switch_on(PI)
        self.assertEqual(admin.count(checks.RESTART_NEXT_ROUTE), 1)
        self.assertEqual(admin.sent.index(checks.RESTART_NEXT_ROUTE), 1)
        self.workspace.assert_called_once_with(PI, "workspace", checks.START_WAIT_SECONDS)

    def test_the_request_is_a_post_with_an_empty_body(self):
        # The admin answers a body of `{}` with 400 request.unreadable and takes only an empty one, as measured on
        # next4.
        admin = self.admin([SWITCHED_OFF, next_state()])
        checks.switch_on(PI)
        self.assertEqual(admin.requests[1], (checks.RESTART_NEXT_ROUTE, b"", "POST"))

    def test_a_next_that_stays_switched_off_fails_within_the_deadline(self):
        admin = self.admin([SWITCHED_OFF])
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.switch_on(PI)
        self.assertLess(time.monotonic() - started, 2 * QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not run", str(raised.exception))
        self.assertEqual(admin.count(checks.RESTART_NEXT_ROUTE), 1)
        self.workspace.assert_not_called()

    def test_a_request_previous_does_not_take_fails(self):
        admin = self.admin([SWITCHED_OFF], {testloop.ACCEPTED_MEMBER: False, testloop.REASON_MEMBER: "previous_busy"})
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.switch_on(PI)
        self.assertIn("previous_busy", str(raised.exception))
        self.assertEqual(admin.sent, [testloop.SYSTEM_STATE_ROUTE, checks.RESTART_NEXT_ROUTE])
        self.workspace.assert_not_called()

    def test_a_next_that_does_not_show_it_is_off_is_not_asked(self):
        admin = self.admin([next_state()])
        with self.assertRaises(checks.CheckFailed):
            checks.switch_on(PI)
        self.assertEqual(admin.count(checks.RESTART_NEXT_ROUTE), 0)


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


class PowerOffTest(QuickWaits):
    """NeXTSTEP is shut down from its Power panel with the power key once and Return, and the wait ends once the
    status says the NeXT no longer runs (testloop.runs()). The screen, the keys and the status are played by
    stand-ins, and any other request to the Pi fails the test (StandInAdmin)."""

    def setUp(self):
        super().setUp()
        self.admin([next_state()])
        for module, name, value in ((checks, "PANEL_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "OFF_WAIT_SECONDS", QUICK_SECONDS),
                                    (checks, "extend_lease", lambda host, who: None),
                                    (testloop, "POLL_SECONDS", QUICK_POLL_SECONDS)):
            patched = unittest.mock.patch.object(module, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def stand_ins(self, workspace=True, panel=True, off_without_panel=False, off_after_return=True):
        """The screen, the keys and the status, and the list of the keys pressed: the screen shows the Workspace where
        WORKSPACE and the Power panel once the power key was pressed where PANEL; the NeXT stops running once the power
        key was pressed where OFF_WITHOUT_PANEL, and from the ASKS_UNTIL_OFF-th ask after Return where
        OFF_AFTER_RETURN. ASKED counts the asks of the status after Return."""
        presses = []
        self.asked = 0

        def shows(host, name):
            if name == "workspace":
                return workspace
            return name == "power_panel" and panel and testloop.USAGE_F10 in presses

        def runs(host):
            if testloop.USAGE_RETURN in presses:
                self.asked += 1
                return not off_after_return or self.asked < ASKS_UNTIL_OFF
            return not (off_without_panel and testloop.USAGE_F10 in presses)

        for name, value in (("shows", shows), ("runs", runs), ("key", lambda host, usage: presses.append(usage))):
            patched = unittest.mock.patch.object(testloop, name, value)
            patched.start()
            self.addCleanup(patched.stop)
        return presses

    def test_the_panel_is_confirmed_and_the_wait_ends_once_the_next_no_longer_runs(self):
        presses = self.stand_ins()
        panel, off = checks.power_off(PI, SESSION)
        self.assertEqual(presses, [testloop.USAGE_F10, testloop.USAGE_RETURN])
        self.assertEqual(self.asked, ASKS_UNTIL_OFF)
        self.assertGreaterEqual(panel, 0)
        self.assertGreaterEqual(off, 0)

    def test_a_next_that_switches_itself_off_without_the_panel_gets_no_return(self):
        presses = self.stand_ins(panel=False, off_without_panel=True)
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.power_off(PI, SESSION)
        self.assertIn("without its Power panel", str(raised.exception))
        self.assertEqual(presses, [testloop.USAGE_F10])

    def test_no_key_is_pressed_without_the_workspace(self):
        presses = self.stand_ins(workspace=False)
        with self.assertRaises(checks.CheckFailed):
            checks.power_off(PI, SESSION)
        self.assertEqual(presses, [])

    def test_no_panel_fails_at_the_deadline_with_the_power_key_pressed_once(self):
        presses = self.stand_ins(panel=False)
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.power_off(PI, SESSION)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("no Power panel", str(raised.exception))
        self.assertEqual(presses, [testloop.USAGE_F10])

    def test_a_next_that_still_runs_after_return_fails_at_the_deadline(self):
        self.stand_ins(off_after_return=False)
        started = time.monotonic()
        with self.assertRaises(checks.CheckFailed) as raised:
            checks.power_off(PI, SESSION)
        self.assertLess(time.monotonic() - started, QUICK_SECONDS + LATE_SECONDS)
        self.assertIn("did not switch itself off", str(raised.exception))


class KernelTest(QuickWaits):
    """--kernel refuses a kernel the Pi would not take before anything on it changes, and stops with the NeXT switched
    on again where the kernel does not go onto the Pi after the shutdown."""

    def setUp(self):
        super().setUp()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = folder.name
        self.calls = []
        for module, name, value in (
                (testloop, "status", lambda host: {"model": PI_MODEL, "commit": KERNEL_COMMIT}),
                (checks, "power_off", lambda host, who: self.calls.append("power_off")),
                (checks, "extend_lease", lambda host, who: None),
                (checks, "switch_on", lambda host: self.calls.append("switch_on") or SWITCH_ON_SECONDS),
                (testloop, "wait_for_screen", lambda host, name, seconds: self.calls.append(name)),
                (checks, "wait_for_quiet", lambda host: self.calls.append("quiet") or 0),
                (testloop, "put", lambda host, path: self.calls.append("put")),
                (testloop, "key", lambda host, usage: self.calls.append(usage))):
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

    def test_a_kernel_that_does_not_go_on_switches_the_next_on_again_and_runs_no_check(self):
        self.restart(testloop.TestLoopError("%s did not come back within 120 s" % PI))
        kernel = self.kernel(LOADED_KERNEL)
        errors = io.StringIO()
        with unittest.mock.patch.object(testloop, "require_lease"), \
                unittest.mock.patch.object(checks, "run_check") as checked, contextlib.redirect_stderr(errors):
            returned = checks.main([PI, checks.KERNEL_OPTION, kernel, "cores", testloop.WHO_OPTION, SESSION])
        self.assertEqual(returned, checks.EXIT_FAILED)
        checked.assert_not_called()
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "switch_on"])
        self.assertIn("did not go onto", errors.getvalue())
        self.assertIn("switched on again", errors.getvalue())
        self.assertIn("no check ran", errors.getvalue())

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
        returned, checked, printed, _ = self.run_main(checks.STARTS_OPTION, "2", "tcp", "restart")
        self.assertEqual(returned, checks.EXIT_OK)
        self.assertEqual(self.calls, ["power_off", ("restart", KERNEL_COMMIT), "workspace"] * 2)
        self.assertEqual(len(checked), 4)
        for start in (line for line in printed.splitlines() if " start " in line):
            self.assertEqual(self.step_names(start), [checks.STEP_SHUTDOWN, checks.STEP_RESTART, checks.STEP_WORKSPACE])

    def test_a_slow_upload_fails_the_series_after_the_line_of_its_start(self):
        self.restart({"commit": KERNEL_COMMIT})
        with unittest.mock.patch.object(checks, "UPLOAD_SECONDS_MAX", EVERY_UPLOAD_IS_SLOW):
            returned, checked, printed, errors = self.run_main(checks.KERNEL_OPTION, self.kernel(LOADED_KERNEL),
                                                               checks.STARTS_OPTION, "2", "cores")
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(checked, [])
        self.assertEqual(self.calls, ["power_off", "put", ("restart", KERNEL_COMMIT), "workspace", "quiet"])
        self.assertIn(checks.STEP_UPLOAD, printed)
        self.assertIn("more than the %d s an upload may take" % EVERY_UPLOAD_IS_SLOW, errors)
        self.assertIn("no check ran", errors)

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

    def test_a_restart_that_does_not_come_back_switches_the_next_on_again_and_stops_the_series(self):
        self.restart(testloop.TestLoopError("%s did not come back within 120 s" % PI))
        returned, checked, _, errors = self.run_main(checks.STARTS_OPTION, "4", "cores")
        self.assertEqual(returned, checks.EXIT_FAILED)
        self.assertEqual(checked, [])
        self.assertEqual(self.calls, ["power_off", ("restart", KERNEL_COMMIT), "switch_on"])
        self.assertIn("did not restart into %s" % KERNEL_COMMIT, errors)
        self.assertIn("switched on again", errors)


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

    def test_a_crop_keeps_its_pixels(self):
        ppm = paint(picture(), 3, 4, 5, 6, WHITE)
        cropped = checks.crop(bytes(ppm), (3, 4, 6, 7))
        self.assertEqual(screens.picture(cropped), (3, 3, WHITE * 2 + BACKGROUND + WHITE * 2 + BACKGROUND + BACKGROUND * 3))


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


def tcp_phase(outcomes, probe):
    """A tcp_load.PhaseResult of the phase meant to come to DONE whose connections came to OUTCOMES and whose
    requests after it came to PROBE, both dicts."""
    return tcp_load.PhaseResult(TCP_PHASE, tcp_load.Outcome.DONE, collections.Counter(outcomes),
                                collections.Counter(probe))


class TcpTest(unittest.TestCase):
    """The tcp check reads the faults from the part of the log written during the load, and fails on any of them, on
    a phase that did not hold, and on a Workspace that is gone."""

    HELD = tcp_phase({tcp_load.Outcome.DONE: 100}, {tcp_load.Outcome.ANSWERED: 20})
    REFUSED = tcp_phase({tcp_load.Outcome.DONE: 99, tcp_load.Outcome.REFUSED: 1}, {tcp_load.Outcome.ANSWERED: 20})

    def test_the_log_since_is_what_was_appended(self):
        self.assertEqual(checks.log_since(LOG_BEFORE, LOG_BEFORE + TCP_FAULT_LINE), TCP_FAULT_LINE)

    def test_a_log_started_anew_is_read_whole(self):
        self.assertEqual(checks.log_since(LOG_BEFORE, TCP_FAULT_LINE), TCP_FAULT_LINE)

    def test_only_the_lines_of_a_tcp_fault_are_faults(self):
        log = LOG_BEFORE + TCP_FAULT_LINE + HANDLE_FAULT_LINE
        self.assertEqual(checks.tcp_faults(log), [TCP_FAULT_LINE.strip(), HANDLE_FAULT_LINE.strip()])
        self.assertEqual(checks.tcp_faults(LOG_BEFORE), [])

    def check(self, results, appended="", workspace=True):
        """Runs the tcp check on PI against a load that came to RESULTS, a log that grew by APPENDED meanwhile, and a
        screen that shows the Workspace where WORKSPACE, and returns its line."""
        with unittest.mock.patch.object(testloop, "answering_address", return_value=PI_ADDRESS), \
                unittest.mock.patch.object(testloop, "read_log", side_effect=[LOG_BEFORE, LOG_BEFORE + appended]), \
                unittest.mock.patch.object(testloop, "shows_workspace", return_value=workspace), \
                unittest.mock.patch.object(tcp_load, "run", return_value=results) as run:
            text = checks.check_tcp(PI)
        run.assert_called_once_with(tcp_load.Target(PI_ADDRESS, PI))
        return text

    def test_a_load_that_held_without_faults_passes(self):
        self.assertEqual(self.check([self.HELD]), "%s 100/100 done, then 20/20 answered; no TCP fault in the log"
                         % TCP_PHASE)

    def test_a_fault_in_the_log_fails_the_check(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check([self.HELD], TCP_FAULT_LINE)
        self.assertIn("1 TCP fault in the log, the first: %s" % TCP_FAULT_LINE.strip(), str(raised.exception))

    def test_a_phase_that_did_not_hold_fails_the_check(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check([self.HELD, self.REFUSED])
        self.assertIn("99/100 done, 1 refused", str(raised.exception))

    def test_a_workspace_gone_after_the_load_fails_the_check(self):
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check([self.HELD], workspace=False)
        self.assertIn("the Workspace is not on the screen afterwards", str(raised.exception))


@unittest.skipUnless(checks.CONNECTION_INFO_OPTION, "this system's sockets give no TCP_CONNECTION_INFO")
class WindowTest(unittest.TestCase):
    """The window check reads the window a listener on this Mac offers from a connection to it, and fails where the
    window is smaller than the least or the listener takes no connection."""

    def setUp(self):
        self.listener = socket.socket()
        self.addCleanup(self.listener.close)
        self.listener.bind((LOOPBACK, 0))
        self.listener.listen()
        self.address = self.listener.getsockname()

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
            self.assertEqual(self.check(PI_WINDOW), "the admin offers a window of %d bytes" % PI_WINDOW)
            with self.assertRaises(checks.CheckFailed) as raised:
                self.check(PI_WINDOW + 1)
        self.assertIn("fewer than the %d bytes" % (PI_WINDOW + 1), str(raised.exception))

    def test_an_admin_that_takes_no_connection_fails(self):
        self.listener.close()
        with self.assertRaises(checks.CheckFailed) as raised:
            self.check(1)
        self.assertIn("took no connection", str(raised.exception))


class CommandTest(unittest.TestCase):
    """The command line chooses the checks, and nothing reaches a Pi without a session."""

    def test_no_check_named_runs_the_default_ones(self):
        self.assertEqual(checks.chosen_checks([]), list(checks.DEFAULT_CHECKS))

    def test_named_checks_run_in_their_order(self):
        self.assertEqual(checks.chosen_checks(["restart", "cores"]), ["cores", "restart"])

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
        self.assertEqual(checks.take_starts(["next4", checks.STARTS_OPTION, "30", "tcp"]), (["next4", "tcp"], 30))
        self.assertEqual(checks.take_starts(["next4", "tcp", checks.STARTS_OPTION, "2"]), (["next4", "tcp"], 2))
        self.assertEqual(checks.take_starts(["next4", "tcp"]), (["next4", "tcp"], None))
        for arguments in (["next4", checks.STARTS_OPTION],
                          ["next4", checks.STARTS_OPTION, "2", checks.STARTS_OPTION, "2"],
                          *(["next4", checks.STARTS_OPTION, count] for count in ("0", "-3", "x", "3.5", "²"))):
            with self.subTest(arguments=arguments):
                self.assertIsNone(checks.take_starts(arguments))
        with unittest.mock.patch.object(testloop, "exchange") as sent, unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main(["next4", checks.STARTS_OPTION, "0", testloop.WHO_OPTION, "me"]),
                             checks.EXIT_USAGE)
        sent.assert_not_called()


if __name__ == "__main__":
    unittest.main()

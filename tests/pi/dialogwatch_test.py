#!/usr/bin/env python3
"""Tests of dialogwatch.py: a dialog told by its region, the STABLE_SECONDS
it shows before it is answered and between two answers, a Pi without a test
build that is left alone, a Pi that refuses the password and is not asked
again, a Pi that does not answer or fails while the other is watched until
Ctrl-C, the log line, the missing password, and one poll against an admin.

    python3 tests/pi/dialogwatch_test.py

The Pis are played by stand-ins for testloop's requests and, in one test, by
testloop_test.StandInAdmin. screens.json is played by a small dict of
synthetic pixels, so no test depends on the measured entries. The tests
give the watcher its time, so none waits for STABLE_SECONDS.
"""

import _thread
import contextlib
import datetime
import hashlib
import io
import json
import os
import shutil
import tempfile
import threading
import unittest
import unittest.mock

import dialogwatch
import pilock
import screens
import testloop
import testloop_test

# The synthetic screenshot: its size, the largest value of a color in it,
# and the region its dialog is told by (left, top, right, bottom).
SCREEN_WIDTH = 4
SCREEN_HEIGHT = 2
COLOR_MAX = 255
DIALOG_REGION = [0, 0, 2, 1]
# The pixels in DIALOG_REGION: two of one row.
DIALOG_REGION_PIXELS = 2
# The color of every pixel of a screen that shows the dialog, and of one
# that shows something else.
DIALOG_PIXEL = b"\x10\x20\x30"
OTHER_PIXEL = b"\x00\x00\x00"
# A dialog that ANSWERS answers, and one that screens.json names without an
# answer.
ANSWERED_DIALOG = "power_panel"
UNANSWERED_DIALOG = "f12_menu"
# A name identify() never gives, for a dialog that replaces another.
ANOTHER_DIALOG = "another_dialog"
# A moment within STABLE_SECONDS of a dialog's first showing, in seconds.
EARLY_SECONDS = 10
# The hosts of the tests that poll more than one Pi.
WATCHED_HOST = "next4.fritz.box"
SILENT_HOST = "next5.fritz.box"
FAILING_HOST = "next6.fritz.box"
# The answers the watcher gives before the test interrupts it, and how
# often it polls each Pi in that test, in seconds.
POLLS_BEFORE_INTERRUPT = 3
QUICK_POLL_SECONDS = 0.01
# The HTTP status the admin refuses a wrong password with
# (interface/admin-frame/connection_test.cpp).
FORBIDDEN = 403
# The USB HID usage close_panel() presses: Keyboard Spacebar.
TEST_USAGE = 0x2C
# The session that holds a Pi in the lease tests, and how long its lease lasts, in seconds.
HOLDER = "P061"
LEASE_SECONDS = 600
# held_by() as the module gives it, before a test replaces it.
REAL_HELD_BY = dialogwatch.held_by
# The polls a loop test waits for: more than one shows that the loop went on
# after the first: `2`.
POLLS_TO_GO_ON = 2


def close_panel(host):
    """Presses TEST_USAGE on HOST, the answer a test gives the dialog ANSWERED_DIALOG, and returns True."""
    testloop.key(host, TEST_USAGE)
    return True


def ppm(pixel):
    """A binary PPM of SCREEN_WIDTH by SCREEN_HEIGHT pixels, each PIXEL."""
    return b"P6\n%d %d\n%d\n" % (SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_MAX) + pixel * (SCREEN_WIDTH * SCREEN_HEIGHT)


# screens.json as the tests have it: the answered dialog shows on a screen
# of DIALOG_PIXEL, the unanswered one on a screen of OTHER_PIXEL. The SHA-1s
# are taken of the pixels themselves, not through screens.region_sha1.
TEST_SCREENS = {
    ANSWERED_DIALOG: {"region": DIALOG_REGION,
                      "sha1": hashlib.sha1(DIALOG_PIXEL * DIALOG_REGION_PIXELS).hexdigest()},
    UNANSWERED_DIALOG: {"region": DIALOG_REGION,
                        "sha1": hashlib.sha1(OTHER_PIXEL * DIALOG_REGION_PIXELS).hexdigest()},
}


class Watching(unittest.TestCase):
    """Gives a test TEST_SCREENS in place of screens.json, and puts back
    every module attribute a test replaces."""

    TESTLOOP_NAMES = ("status", "screenshot", "key", "read_log", "request")
    DIALOGWATCH_NAMES = ("STABLE_SECONDS", "POLL_SECONDS", "HOSTS", "ANSWERS", "held_by")

    def setUp(self):
        for module, names in ((testloop, self.TESTLOOP_NAMES), (dialogwatch, self.DIALOGWATCH_NAMES),
                              (screens, ("load_screens", "shows"))):
            for name in names:
                self.addCleanup(setattr, module, name, getattr(module, name))
        screens.load_screens = lambda: TEST_SCREENS
        dialogwatch.ANSWERS = {ANSWERED_DIALOG: close_panel}
        dialogwatch.held_by = lambda host: None

    def stand_in_pis(self, pis):
        """Plays the Pis in PIS, a dict from a host to the status it gives or
        the exception it raises. Each shows the answered dialog. Returns the
        hosts screenshot and the keys pressed, as lists of (host, usage)."""
        screenshots, presses = [], []

        def status(host):
            """HOST's status from PIS, or its exception raised."""
            if isinstance(pis[host], Exception):
                raise pis[host]
            return pis[host]

        def screenshot(host):
            """A screen that shows the answered dialog, noted for HOST."""
            screenshots.append(host)
            return ppm(DIALOG_PIXEL)

        testloop.status = status
        testloop.screenshot = screenshot
        testloop.key = lambda host, usage: presses.append((host, usage))
        testloop.request = lambda host, path, data=None, method="GET", timeout=None, repeatable=None: json.dumps(
            {"previous": {"dialog": "none"}}).encode("utf-8")
        return screenshots, presses


class IdentifyTest(Watching):
    """identify(): the dialogs ANSWERS and screens.json both name."""

    def test_a_dialog_is_told_by_its_region(self):
        self.assertEqual(dialogwatch.identify(ppm(DIALOG_PIXEL)), ANSWERED_DIALOG)

    def test_a_screen_entry_without_an_answer_is_no_dialog(self):
        self.assertIsNone(dialogwatch.identify(ppm(OTHER_PIXEL)))

    def test_identify_uses_the_shared_screen_comparison(self):
        screens.shows = lambda image, name: name == ANSWERED_DIALOG
        self.assertEqual(dialogwatch.identify(ppm(OTHER_PIXEL)), ANSWERED_DIALOG)


class DueTest(unittest.TestCase):
    """due(): STABLE_SECONDS before an answer and between two answers."""

    def test_a_dialog_is_answered_once_it_has_shown_for_stable_seconds(self):
        watch = {}
        stable = dialogwatch.STABLE_SECONDS
        self.assertFalse(dialogwatch.due(watch, ANSWERED_DIALOG, 0))
        self.assertFalse(dialogwatch.due(watch, ANSWERED_DIALOG, stable - 1))
        self.assertTrue(dialogwatch.due(watch, ANSWERED_DIALOG, stable))

    def test_an_answer_is_not_repeated_within_stable_seconds(self):
        watch = {}
        stable = dialogwatch.STABLE_SECONDS
        dialogwatch.due(watch, ANSWERED_DIALOG, 0)
        self.assertTrue(dialogwatch.due(watch, ANSWERED_DIALOG, stable))
        self.assertFalse(dialogwatch.due(watch, ANSWERED_DIALOG, stable + 1))
        self.assertFalse(dialogwatch.due(watch, ANSWERED_DIALOG, 2 * stable - 1))
        self.assertTrue(dialogwatch.due(watch, ANSWERED_DIALOG, 2 * stable))

    def test_a_dialog_that_goes_away_starts_again(self):
        watch = {}
        stable = dialogwatch.STABLE_SECONDS
        dialogwatch.due(watch, ANSWERED_DIALOG, 0)
        dialogwatch.due(watch, None, EARLY_SECONDS)
        back = EARLY_SECONDS + 1
        dialogwatch.due(watch, ANSWERED_DIALOG, back)
        self.assertFalse(dialogwatch.due(watch, ANSWERED_DIALOG, back + stable - 1))
        self.assertTrue(dialogwatch.due(watch, ANSWERED_DIALOG, back + stable))

    def test_a_dialog_that_is_replaced_starts_again(self):
        watch = {}
        stable = dialogwatch.STABLE_SECONDS
        dialogwatch.due(watch, ANSWERED_DIALOG, 0)
        self.assertFalse(dialogwatch.due(watch, ANOTHER_DIALOG, EARLY_SECONDS))
        self.assertFalse(dialogwatch.due(watch, ANOTHER_DIALOG, stable))
        self.assertTrue(dialogwatch.due(watch, ANOTHER_DIALOG, EARLY_SECONDS + stable))


class WatchHostTest(Watching):
    """watch_host() with stand-ins for the Pis, and the log line."""

    def test_a_pi_without_a_test_build_is_never_looked_at_or_pressed(self):
        screenshots, presses = self.stand_in_pis({WATCHED_HOST: {"test_build": False}})
        lines = []
        watch = {}
        for now in (0, dialogwatch.STABLE_SECONDS, 2 * dialogwatch.STABLE_SECONDS):
            dialogwatch.watch_host(WATCHED_HOST, watch, now, lines.append)
        self.assertEqual((screenshots, presses), ([], []))
        self.assertEqual([line.split(" ", 2)[1:] for line in lines],
                         [[WATCHED_HOST, dialogwatch.STATE_NOT_TEST_BUILD]])

    def test_a_pi_that_refuses_the_password_is_not_asked_again(self):
        asked = []

        def status(host):
            """Refuses the password, as an admin with another one does."""
            asked.append(host)
            raise testloop.Refused("POST", "/api/session", FORBIDDEN,
                                   json.dumps({"ok": False, "reason": dialogwatch.REASON_PASSWORD_REFUSED}))

        testloop.status = status
        lines = []
        watch = {}
        for now in (0, dialogwatch.STABLE_SECONDS, 2 * dialogwatch.STABLE_SECONDS):
            dialogwatch.watch_host(WATCHED_HOST, watch, now, lines.append)
        self.assertEqual(asked, [WATCHED_HOST])
        self.assertEqual([line.split(" ", 2)[1:] for line in lines],
                         [[WATCHED_HOST, dialogwatch.STATE_PASSWORD_REFUSED]])

    def test_the_answer_line_has_the_time_the_pi_the_dialog_and_the_answer(self):
        self.stand_in_pis({WATCHED_HOST: {"test_build": True}})
        lines = []
        watch = {}
        dialogwatch.watch_host(WATCHED_HOST, watch, 0, lines.append)
        dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.STABLE_SECONDS, lines.append)
        when, host, dialog, answer = lines[-1].split(" ")
        self.assertIsNotNone(datetime.datetime.fromisoformat(when).tzinfo)
        self.assertEqual((host, dialog, answer),
                         (WATCHED_HOST, ANSWERED_DIALOG, close_panel.__name__))

    def test_the_log_line_gives_the_local_time_to_the_second(self):
        when = datetime.datetime(2026, 11, 2, 14, 3, 12, 500,
                                 tzinfo=datetime.timezone(datetime.timedelta(hours=1)))
        self.assertEqual(dialogwatch.log_line(when, WATCHED_HOST, ANSWERED_DIALOG, close_panel.__name__),
                         "2026-11-02T14:03:12+01:00 next4.fritz.box power_panel close_panel")


def log_of(*events):
    """A Pi's log with the EVENTS, one line each, after a line of kernel noise."""
    return "Nov  2 17:55:21.47 prvsly: speed 116%\n" + "".join(
        "Nov  2 17:56:30.21 prvsly: %s\n" % event for event in events)


class NoStartDiskTest(Watching):
    """No Start Disk uses structured state and native recovery, never pixels."""

    def setUp(self):
        super().setUp()
        dialogwatch.ANSWERS[dialogwatch.NO_START_DISK] = dialogwatch.answer_no_start_disk
        testloop.status = lambda host: {"test_build": True}

    def test_every_no_start_disk_variant_is_recognized(self):
        for variant in ("no_start_disk_scsi", "no_start_disk_optical", "no_start_disk_floppy"):
            with self.subTest(variant=variant):
                requests = []

                def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
                    requests.append(path)
                    return json.dumps({"previous": {"dialog": variant}}).encode("utf-8")

                testloop.request = request
                self.assertEqual(dialogwatch.no_start_disk_dialog(WATCHED_HOST), dialogwatch.NO_START_DISK)
                self.assertEqual(requests, ["/api/test/system-state"])

    def test_another_structured_dialog_is_not_no_start_disk(self):
        testloop.request = lambda host, path, data=None, method="GET", timeout=None, repeatable=None: json.dumps(
            {"previous": {"dialog": "power_panel"}}).encode("utf-8")
        self.assertIsNone(dialogwatch.no_start_disk_dialog(WATCHED_HOST))

    def test_recovery_reports_only_acceptance(self):
        for accepted, expected in ((True, True), (False, False)):
            with self.subTest(accepted=accepted):
                calls = []

                def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
                    calls.append((path, data, method))
                    return json.dumps({"accepted": accepted}).encode("utf-8")

                testloop.request = request
                self.assertEqual(dialogwatch.answer_no_start_disk(WATCHED_HOST), expected)
                self.assertEqual(calls, [("/api/test/start-from-disk", b"", "POST")])

    def test_watch_host_recovers_every_variant_without_a_screenshot(self):
        for variant in ("no_start_disk_scsi", "no_start_disk_optical", "no_start_disk_floppy"):
            with self.subTest(variant=variant):
                calls = []

                def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
                    calls.append((method, path))
                    if method == "POST":
                        return b'{"accepted":true}'
                    return json.dumps({"previous": {"dialog": variant}}).encode("utf-8")

                testloop.request = request
                testloop.screenshot = lambda host: self.fail("No Start Disk must not request a screenshot")
                lines = []
                watch = {}
                dialogwatch.watch_host(WATCHED_HOST, watch, 0, lines.append)
                dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.STABLE_SECONDS, lines.append)
                self.assertEqual(calls, [("GET", "/api/test/system-state"),
                                         ("GET", "/api/test/system-state"),
                                         ("POST", "/api/test/start-from-disk")])
                self.assertEqual(lines[-1].split(" ", 2)[2],
                                 "%s %s" % (dialogwatch.NO_START_DISK, dialogwatch.answer_no_start_disk.__name__))

    def test_another_dialog_keeps_the_screenshot_path(self):
        calls = []

        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            self.assertEqual(method, "GET")
            calls.append(path)
            return json.dumps({"previous": {"dialog": "power_panel"}}).encode("utf-8")

        screenshots = []
        presses = []
        testloop.request = request
        testloop.screenshot = lambda host: screenshots.append(host) or ppm(DIALOG_PIXEL)
        testloop.key = lambda host, usage: presses.append((host, usage))
        lines = []
        watch = {}
        dialogwatch.watch_host(WATCHED_HOST, watch, 0, lines.append)
        dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.STABLE_SECONDS, lines.append)
        self.assertEqual(calls, ["/api/test/system-state", "/api/test/system-state"])
        self.assertEqual(screenshots, [WATCHED_HOST, WATCHED_HOST])
        self.assertEqual(presses, [(WATCHED_HOST, TEST_USAGE)])
        self.assertEqual(lines[-1].split(" ", 2)[2], "%s %s" % (ANSWERED_DIALOG, close_panel.__name__))

    def test_utcp_unavailable_keeps_visual_dialogs_working(self):
        for name, answer, usage in (("power_panel", close_panel, TEST_USAGE),
                                    ("switched_off", dialogwatch.answer_switched_off, testloop.USAGE_RETURN)):
            with self.subTest(dialog=name):
                def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
                    raise testloop.Refused(method, path, FORBIDDEN, '{"reason":"utcp.unavailable"}')

                screenshots = []
                presses = []
                testloop.request = request
                testloop.screenshot = lambda host: screenshots.append(host) or ppm(DIALOG_PIXEL)
                testloop.key = lambda host, pressed: presses.append((host, pressed))
                screens.load_screens = lambda: {name: TEST_SCREENS[ANSWERED_DIALOG]}
                dialogwatch.ANSWERS = {name: answer}
                lines = []
                watch = {}
                dialogwatch.watch_host(WATCHED_HOST, watch, 0, lines.append)
                dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.STABLE_SECONDS, lines.append)
                self.assertEqual(screenshots, [WATCHED_HOST, WATCHED_HOST])
                self.assertEqual(presses, [(WATCHED_HOST, usage)])
                self.assertEqual(lines[-1].split(" ", 2)[2], "%s %s" % (name, answer.__name__))

    def test_utcp_unavailable_does_not_use_visual_no_start_disk_recovery(self):
        def request(host, path, data=None, method="GET", timeout=None, repeatable=None):
            raise testloop.Refused(method, path, FORBIDDEN, '{"reason":"utcp.unavailable"}')

        screenshots = []
        testloop.request = request
        testloop.screenshot = lambda host: screenshots.append(host) or ppm(DIALOG_PIXEL)
        testloop.key = lambda host, usage: self.fail("No Start Disk must not be recovered while UTCP is off")
        screens.load_screens = lambda: {dialogwatch.NO_START_DISK: TEST_SCREENS[ANSWERED_DIALOG]}
        lines = []
        watch = {}
        dialogwatch.watch_host(WATCHED_HOST, watch, 0, lines.append)
        dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.STABLE_SECONDS, lines.append)
        self.assertEqual(screenshots, [WATCHED_HOST, WATCHED_HOST])
        self.assertEqual([line.split(" ", 2)[2] for line in lines], [dialogwatch.STATE_WATCHED])


class PowerPanelTest(Watching):
    """answer_power_panel(): Return only while a request to switch the NeXT off waits."""

    def answer_with(self, log):
        """Answers the Power panel on WATCHED_HOST with LOG as its log; returns the answer and the keys pressed."""
        testloop.read_log = lambda host: log
        presses = []
        testloop.key = lambda host, usage: presses.append((host, usage))
        return dialogwatch.answer_power_panel(WATCHED_HOST), presses

    def test_a_request_that_still_waits_is_left_to_the_next(self):
        asked = dialogwatch.POWER_ASKED + ", and then the Pi restarts"
        self.assertEqual(self.answer_with(log_of(asked)), (False, []))

    def test_return_turns_the_next_off_after_a_request_lapsed(self):
        asked = dialogwatch.POWER_ASKED + ", and then the Pi restarts"
        lapsed = dialogwatch.POWER_LAPSED + "; the Pi stays on"
        self.assertEqual(self.answer_with(log_of(asked, lapsed)), (True, [(WATCHED_HOST, testloop.USAGE_RETURN)]))

    def test_nothing_is_pressed_once_the_next_switched_itself_off(self):
        asked = dialogwatch.POWER_ASKED + ", and then the Pi restarts"
        self.assertEqual(self.answer_with(log_of(asked, testloop.SWITCHED_OFF)), (False, []))

    def test_nothing_is_pressed_without_a_request(self):
        self.assertEqual(self.answer_with(log_of(testloop.SWITCHED_OFF)), (False, []))
        self.assertEqual(self.answer_with(""), (False, []))

    def test_a_declined_answer_writes_no_answer_line(self):
        testloop.read_log = lambda host: log_of(testloop.SWITCHED_OFF)
        screenshots, presses = self.stand_in_pis({WATCHED_HOST: {"test_build": True}})
        dialogwatch.ANSWERS = {ANSWERED_DIALOG: dialogwatch.answer_power_panel}
        lines = []
        watch = {}
        for now in (0, dialogwatch.STABLE_SECONDS):
            dialogwatch.watch_host(WATCHED_HOST, watch, now, lines.append)
        self.assertEqual(presses, [])
        self.assertEqual([line.split(" ", 2)[2] for line in lines], [dialogwatch.STATE_WATCHED])


class HeldTest(Watching):
    """held_by() reads pilock.py's leases, and watch_host() leaves a held Pi alone."""

    def setUp(self):
        super().setUp()
        self.root = tempfile.mkdtemp(prefix="dialogwatch-test-")
        self.addCleanup(shutil.rmtree, self.root, True)
        self.addCleanup(setattr, pilock, "LOCK_ROOT", pilock.LOCK_ROOT)
        pilock.LOCK_ROOT = self.root

    def hold(self, until):
        """Writes a lease of WHO on next4 that lasts until UNTIL, as pilock.py writes it."""
        folder = os.path.join(self.root, "next4")
        os.makedirs(folder)
        with open(os.path.join(folder, pilock.OWNER_FILE), "w", encoding="utf-8") as handle:
            json.dump({"who": HOLDER, "until": until}, handle)

    def test_a_lease_names_its_holder_until_it_runs_out(self):
        self.hold(pilock.now() + LEASE_SECONDS)
        self.assertEqual(REAL_HELD_BY(WATCHED_HOST), HOLDER)

    def test_an_expired_lease_or_none_is_no_holder(self):
        self.assertIsNone(REAL_HELD_BY(WATCHED_HOST))
        self.hold(pilock.now() - 1)
        self.assertIsNone(REAL_HELD_BY(WATCHED_HOST))

    def test_a_held_pi_is_answered_only_after_held_stable_seconds(self):
        self.assertGreater(dialogwatch.HELD_STABLE_SECONDS, dialogwatch.STABLE_SECONDS)
        presses = self.stand_in_pis({WATCHED_HOST: {"test_build": True}})[1]
        dialogwatch.held_by = lambda host: HOLDER
        lines = []
        watch = {}
        for now in (0, dialogwatch.HELD_STABLE_SECONDS - 1):
            dialogwatch.watch_host(WATCHED_HOST, watch, now, lines.append)
        self.assertEqual(presses, [])
        dialogwatch.watch_host(WATCHED_HOST, watch, dialogwatch.HELD_STABLE_SECONDS, lines.append)
        self.assertEqual(presses, [(WATCHED_HOST, TEST_USAGE)])
        self.assertEqual([line.split(" ", 2)[2] for line in lines],
                         ["%s %s" % (dialogwatch.STATE_HELD, HOLDER),
                          "%s %s" % (ANSWERED_DIALOG, close_panel.__name__)])


class SwitchedOffTest(Watching):
    """answer_switched_off(): Return switches the NeXT on again."""

    def test_return_switches_the_next_on(self):
        presses = []
        testloop.key = lambda host, usage: presses.append((host, usage))
        self.assertTrue(dialogwatch.answer_switched_off(WATCHED_HOST))
        self.assertEqual(presses, [(WATCHED_HOST, testloop.USAGE_RETURN)])


class SignedIn(Watching):
    """Gives a test the admin password of testloop_test.StandInAdmin, and
    puts the environment and testloop's sessions back after."""

    def setUp(self):
        super().setUp()
        environment = unittest.mock.patch.dict(os.environ, {testloop.PASSWORD_VARIABLE: testloop_test.PASSWORD})
        environment.start()
        self.addCleanup(environment.stop)
        os.environ.pop(testloop.PASSWORD_FILE_VARIABLE, None)
        self.addCleanup(testloop.SESSIONS.clear)
        self.addCleanup(testloop.ANSWERING.clear)


class MainTest(SignedIn):
    """main(): the loop over the Pis, Ctrl-C and the missing password."""

    def test_a_pi_that_fails_does_not_stop_the_other(self):
        dialogwatch.HOSTS = (SILENT_HOST, FAILING_HOST, WATCHED_HOST)
        dialogwatch.STABLE_SECONDS = 0
        dialogwatch.POLL_SECONDS = QUICK_POLL_SECONDS
        _, presses = self.stand_in_pis({SILENT_HOST: testloop.NoAnswer("GET /api/status: timed out"),
                                        FAILING_HOST: ValueError("not JSON"),
                                        WATCHED_HOST: {"test_build": True}})

        def key(host, usage):
            """Notes the key, and presses Ctrl-C at the
            POLLS_BEFORE_INTERRUPT-th."""
            presses.append((host, usage))
            if len(presses) == POLLS_BEFORE_INTERRUPT:
                _thread.interrupt_main()

        testloop.key = key
        with tempfile.NamedTemporaryFile("r", suffix=".log") as log_file, \
                contextlib.redirect_stdout(io.StringIO()) as printed:
            returned = dialogwatch.main(["--log", log_file.name])
            for thread in threading.enumerate():
                if thread.name in dialogwatch.HOSTS:
                    thread.join()
            logged = log_file.read()
        self.assertEqual(returned, dialogwatch.EXIT_INTERRUPTED)
        self.assertGreaterEqual(len(presses), POLLS_BEFORE_INTERRUPT)
        self.assertEqual(set(presses), {(WATCHED_HOST, TEST_USAGE)})
        self.assertEqual(logged, printed.getvalue())
        states = sorted(line.split(" ", 2)[1:] for line in logged.splitlines() if ANSWERED_DIALOG not in line)
        self.assertEqual(states, [[WATCHED_HOST, dialogwatch.STATE_WATCHED],
                                  [SILENT_HOST, dialogwatch.STATE_UNREACHABLE],
                                  [FAILING_HOST, "%s not JSON" % dialogwatch.STATE_FAILED]])

    def test_no_password_stops_it_before_the_first_poll(self):
        screenshots, presses = self.stand_in_pis({})
        del os.environ[testloop.PASSWORD_VARIABLE]
        with contextlib.redirect_stderr(io.StringIO()) as printed:
            self.assertEqual(dialogwatch.main([]), dialogwatch.EXIT_NO_PASSWORD)
        self.assertIn(testloop.PASSWORD_VARIABLE, printed.getvalue())
        self.assertEqual((screenshots, presses), ([], []))


class LoopTest(SignedIn):
    """watch_forever(): a poll that fails or does not end in time is logged,
    and the next poll comes."""

    def setUp(self):
        super().setUp()
        dialogwatch.POLL_SECONDS = QUICK_POLL_SECONDS
        self.addCleanup(setattr, testloop, "RETRY_SECONDS", testloop.RETRY_SECONDS)
        testloop.RETRY_SECONDS = testloop_test.QUICK_GIVE_UP_SECONDS
        limit = unittest.mock.patch.object(testloop, "ANSWER_DEADLINE_SECONDS",
                                           testloop_test.QUICK_ANSWER_DEADLINE_SECONDS, create=True)
        limit.start()
        self.addCleanup(limit.stop)
        self.addCleanup(setattr, dialogwatch, "watch_host", dialogwatch.watch_host)

    def polls_of(self, host, write):
        """Runs watch_forever() on HOST with WRITE until POLLS_TO_GO_ON polls
        have ended or testloop_test.HUNG_SECONDS have passed; returns how many
        ended."""
        ended = threading.Semaphore(0)
        count = []
        watch_host = dialogwatch.watch_host

        def counted(*arguments):
            """watch_host(), counted once it ends."""
            try:
                watch_host(*arguments)
            finally:
                count.append(True)
                ended.release()

        dialogwatch.watch_host = counted
        stopped = threading.Event()
        worker = threading.Thread(target=dialogwatch.watch_forever, args=(host, write, stopped), daemon=True)
        with contextlib.redirect_stderr(io.StringIO()):
            worker.start()
            for _ in range(POLLS_TO_GO_ON):
                if not ended.acquire(timeout=testloop_test.HUNG_SECONDS):
                    break
            stopped.set()
            worker.join(testloop_test.HUNG_SECONDS)
        return len(count)

    def test_a_pi_whose_answer_never_ends_does_not_stop_the_loop(self):
        lines = []
        with testloop_test.TricklingServer() as server:
            polls = self.polls_of(server.host, lines.append)
        self.assertGreaterEqual(polls, POLLS_TO_GO_ON)
        self.assertEqual([line.split(" ", 2)[2] for line in lines], [dialogwatch.STATE_UNREACHABLE])

    def test_a_line_that_cannot_be_written_does_not_stop_the_loop(self):
        self.stand_in_pis({WATCHED_HOST: {"test_build": False}})

        def write(line):
            """A log that cannot be written, as a full disk or a closed stdout."""
            raise OSError("cannot write %r" % line)

        self.assertGreaterEqual(self.polls_of(WATCHED_HOST, write), POLLS_TO_GO_ON)


class PauseTest(unittest.TestCase):
    """pause_after(): a Pi that is slow to answer is left alone for longer."""

    def test_a_quick_poll_is_followed_by_the_least_pause(self):
        self.assertEqual(dialogwatch.pause_after(0), dialogwatch.POLL_SECONDS)

    def test_a_slow_poll_is_followed_by_a_pause_that_many_times_as_long(self):
        slow = 10
        self.assertEqual(dialogwatch.pause_after(slow), dialogwatch.QUIET_FACTOR * slow)

    def test_a_very_slow_poll_is_followed_by_the_longest_pause(self):
        self.assertEqual(dialogwatch.pause_after(10 * dialogwatch.MAX_POLL_SECONDS), dialogwatch.MAX_POLL_SECONDS)


class AdminTest(SignedIn):
    """watch_host() against testloop_test.StandInAdmin, over HTTP."""

    def test_a_dialog_on_an_admin_is_answered_with_its_key(self):
        bodies = {"/api/status": json.dumps({"test_build": True}).encode("utf-8"),
                  "/api/test/system-state": b'{"previous":{"dialog":"none"}}',
                  "/api/test/screen": ppm(DIALOG_PIXEL)}
        lines = []
        watch = {}
        with testloop_test.StandInAdmin(bodies=bodies) as admin:
            dialogwatch.watch_host(admin.host, watch, 0, lines.append)
            dialogwatch.watch_host(admin.host, watch, dialogwatch.STABLE_SECONDS, lines.append)
        keys = [path for path in admin.paths("POST") if path.startswith("/api/test/key")]
        self.assertEqual(len(keys), 1)
        self.assertIn("usage=%d&" % TEST_USAGE, keys[0])
        self.assertEqual(admin.paths("GET").count("/api/test/screen"), 2)
        self.assertEqual([line.split(" ", 2)[2] for line in lines],
                         [dialogwatch.STATE_WATCHED, "%s %s" % (ANSWERED_DIALOG, close_panel.__name__)])

    def test_no_start_disk_on_an_admin_is_recovered_without_a_screenshot(self):
        dialogwatch.ANSWERS[dialogwatch.NO_START_DISK] = dialogwatch.answer_no_start_disk
        bodies = {"/api/status": json.dumps({"test_build": True}).encode("utf-8"),
                  "/api/test/system-state": b'{"previous":{"dialog":"no_start_disk_scsi"}}',
                  "/api/test/start-from-disk": b'{"accepted":true}'}
        lines = []
        watch = {}
        with testloop_test.StandInAdmin(bodies=bodies) as admin:
            dialogwatch.watch_host(admin.host, watch, 0, lines.append)
            dialogwatch.watch_host(admin.host, watch, dialogwatch.STABLE_SECONDS, lines.append)
        self.assertNotIn("/api/test/screen", admin.paths("GET"))
        self.assertEqual(admin.paths("POST").count("/api/test/start-from-disk"), 1)
        self.assertEqual(lines[-1].split(" ", 2)[2],
                         "%s %s" % (dialogwatch.NO_START_DISK, dialogwatch.answer_no_start_disk.__name__))


if __name__ == "__main__":
    unittest.main()

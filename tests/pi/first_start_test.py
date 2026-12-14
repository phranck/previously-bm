#!/usr/bin/env python3
"""Tests of tests/pi/first_start.py, the imager-hostname check, that need no Pi: the test hostname and the host it
answers at, the `user-data` Raspberry Pi Imager writes, the command line made from the Pi's own, the changes the check
makes and the plan that puts the card back, the check's sequence run against a stand-in for the Pi's first start
(each step that fails, a KeyboardInterrupt, a test name that never answers, a restore step that fails, a release build
that has no routes), the stand-in's reading and writing of the card's files through testloop's requests, and the
check's registration in checks.py.

    python3 tests/pi/first_start_test.py

The Pi is played by FakePi, which keeps the four files of a card and starts as the kernel does at a first start
(PrepareFirstStartHostname() in boards/raspberry-pi/admin/first_start_card.cpp), and by stand-ins for testloop's
requests. Only Python's standard library is needed besides (docs/adr/0008).
"""

import collections
import os
import re
import unittest
import unittest.mock

import checks
import first_start
import pilock
import testloop

# The test Pi the check acts on, its name as pilock.py leases it, the host the check is given, the name it takes and the
# host that name answers at, the model the Pi reports, and the session that holds its lease.
OWN_NAME = "next4"
OWN_HOST = "next4.fritz.box"
TEST_NAME = "imager-next4"
TEST_HOST = "imager-next4.fritz.box"
MODEL = "Raspberry Pi 4 Model B"
OTHER_MODEL = "Raspberry Pi 5 Model B"
SESSION = "first-start-test-session"
# The label the Pi's address is kept under, and the address, which no resolver gives.
ADDRESS_LABEL = "next4.at-its-address"
KEPT_ADDRESS = ("192.0.2.4", 8810)
# Words that stand where a Wi-Fi password and a password hash stand in the card's files; no message and no note holds one.
SECRET_WORDS = ("hunter2-secret", "$6$secrethash", "wifi-psk-secret")

# The four files of a card as the tests have them, with the secret words where the real ones hold secrets.
ORIGINAL_CMDLINE = b"console=serial0,115200 root=PARTUUID=0a1b2c3d-02 rootfstype=ext4 hostname=oldname quiet\n"
ORIGINAL_NETWORK_CONFIG = b'network:\n  wifis:\n    wlan0:\n      password: "wifi-psk-secret"\n'
ORIGINAL_USER_DATA = b"#cloud-config\nusers:\n  - passwd: $6$secrethash\n"
ORIGINAL_SETTINGS = b"machine=turbo\nnetwork=wifi\nhostname=next4\n# hunter2-secret\n"
ORIGINAL_FILES = {
    first_start.CMDLINE_FILE: ORIGINAL_CMDLINE,
    first_start.NETWORK_CONFIG_FILE: ORIGINAL_NETWORK_CONFIG,
    first_start.USER_DATA_FILE: ORIGINAL_USER_DATA,
    first_start.SETTINGS_FILE: ORIGINAL_SETTINGS,
}
# The command line the check writes for ORIGINAL_CMDLINE and a Pi whose settings name the network `wifi`.
CHECK_CMDLINE = b"console=serial0,115200 root=PARTUUID=0a1b2c3d-02 rootfstype=ext4 quiet enable_logging=file network=wifi\n"
# The `user-data` Raspberry Pi Imager v2.0.12 writes for TEST_NAME.
CHECK_USER_DATA = b'#cloud-config\nhostname: "imager-next4"\nmanage_etc_hosts: true\n'

# The events FakePi records, which also name the steps a test makes it fail at.
READ_EVENT = "read %s"
WRITE_EVENT = "write %s"
REMOVE_EVENT = "remove %s"
MODEL_EVENT = "model"
RESTART_EVENT = "restart"
LOCATE_EVENT = "locate"
TEST_NAME_EVENT = "wait for the test name"
TEST_SIGN_IN_EVENT = "sign in under the test name"
LOG_EVENT = "log since the start"
OWN_NAME_EVENT = "wait for the own name"
OWN_SIGN_IN_EVENT = "sign in under the own name"

# What a stand-in's kernel logs before a first start's line, and at a start that is none.
KERNEL_BANNER = "Previously 0.2.0 (abc, Previous r1858)\n"
# The reason the test routes of a release build answer with, which has none of them (interface/admin-frame).
NOT_FOUND_BODY = '{"ok":false,"reason":"request.not-found"}'
NO_FILE_BODY = '{"ok":false,"reason":"test.no-first-start-file"}'
# The status the admin answers a request it refuses with, as the tests name them.
NOT_FOUND = 404
UNAVAILABLE = 503
# Waits shortened for the tests that poll, in seconds: `0.05` and `0`.
QUICK_WAIT_SECONDS = 0.05
NO_POLL_SECONDS = 0


class FakePi:
    """A stand-in for CardPi: the four files of a card (CARD, {name: bytes}, a missing name is a file the card does not
    hold), and a kernel that starts again when RESTART is called (restart()). A start of a card that holds no
    `previously.cfg` is a first start: the Pi takes the hostname of the card's `user-data` (TAKES_NAME, False for a kernel
    that does not), saves it in `previously.cfg` and logs the line of the first start (LOGS_LINE). Any other start
    keeps the hostname `previously.cfg` holds, or the Pi's own. REWRITES_AT_START, bytes, is what the kernel writes
    into `previously.cfg` at every start that is no first start, as one that saves its settings from memory does.
    RELEASE_BUILD makes every read answer 404 `request.not-found`, as a release build's admin does.

    EVENTS lists every call as a string of the *_EVENT constants. FAILURES, which fail() fills, makes a call raise;
    AT_RESTART holds the card as it was at each restart; ASKED_BEFORE_BOOT says whether the test name was asked for
    before the Pi had started again."""

    def __init__(self, files=None, takes_name=True, logs_line=True, release_build=False, answered_model=MODEL):
        """A Pi whose card holds FILES, ORIGINAL_FILES where None."""
        self.own_host = OWN_HOST
        self.own_name = OWN_NAME
        self.test_name = TEST_NAME
        self.test_host = TEST_HOST
        self.card = dict(ORIGINAL_FILES if files is None else files)
        self.takes_name = takes_name
        self.logs_line = logs_line
        self.release_build = release_build
        self.answered_model = answered_model
        self.rewrites_at_start = None
        self.answers_as = OWN_NAME
        self.boots = 0
        self.log = KERNEL_BANNER
        self.events = []
        self.counts = collections.Counter()
        self.failures = {}
        self.at_restart = []
        self.asked_before_boot = False

    def fail(self, event, exception, after=0, times=1):
        """Makes the call EVENT raise EXCEPTION, from its AFTER + 1st call on, TIMES times, and every time where TIMES is
        None."""
        self.failures[event] = (after, times, exception)

    def trip(self, event):
        """Records the call EVENT and raises what fail() asked for at this call."""
        self.events.append(event)
        self.counts[event] += 1
        if event in self.failures:
            after, times, exception = self.failures[event]
            number = self.counts[event] - after
            if number >= 1 and (times is None or number <= times):
                raise exception

    def read_file(self, file_name):
        """The card's file FILE_NAME, or None where it holds none."""
        self.trip(READ_EVENT % file_name)
        if self.release_build:
            raise testloop.Refused("GET", "/api/test/first-start-file", NOT_FOUND, NOT_FOUND_BODY)
        return self.card.get(file_name)

    def write_file(self, file_name, content):
        """Replaces the card's file FILE_NAME with CONTENT."""
        self.trip(WRITE_EVENT % file_name)
        self.card[file_name] = content

    def remove_file(self, file_name):
        """Removes the card's file FILE_NAME."""
        self.trip(REMOVE_EVENT % file_name)
        self.card.pop(file_name, None)

    def model(self):
        """The model the Pi reports under its own name."""
        self.trip(MODEL_EVENT)
        return MODEL

    def restart(self):
        """Starts the Pi again, as the kernel does: a first start where the card holds no `previously.cfg`."""
        self.trip(RESTART_EVENT)
        self.at_restart.append(dict(self.card))
        self.boots += 1
        settings = self.card.get(first_start.SETTINGS_FILE)
        if settings is None:
            found = re.search(rb'hostname: "([^"]+)"', self.card.get(first_start.USER_DATA_FILE, b""))
            name = found.group(1).decode("ascii") if found and self.takes_name else OWN_NAME
            self.card[first_start.SETTINGS_FILE] = b"hostname=" + name.encode("ascii") + b"\n"
            self.log = KERNEL_BANNER + (first_start.FIRST_START_LINE_FORMAT % name + "\n" if self.logs_line else "")
        else:
            name = checks.setting_value(settings, first_start.HOSTNAME_SETTING) or OWN_NAME
            self.log = KERNEL_BANNER
            if self.rewrites_at_start is not None:
                self.card[first_start.SETTINGS_FILE] = self.rewrites_at_start
        self.answers_as = name

    def locate(self):
        """Finds the Pi, which it always is."""
        self.trip(LOCATE_EVENT)

    def wait_for_test_name(self):
        """What the test name answers GET /api/pi with, once the Pi has taken it."""
        self.trip(TEST_NAME_EVENT)
        if self.boots == 0:
            self.asked_before_boot = True
        if self.answers_as != TEST_NAME:
            raise first_start.FirstStartFailed("%s did not answer GET /api/pi within 120 s" % TEST_HOST)
        return {first_start.MODEL_MEMBER: self.answered_model}

    def sign_in_as_test_name(self):
        """Signs in under the test name, which works where the Pi answers to it."""
        self.trip(TEST_SIGN_IN_EVENT)
        if self.answers_as != TEST_NAME:
            raise testloop.TestLoopError("nothing answers to %s" % TEST_HOST)

    def log_since_start(self):
        """The log since the Pi's last start."""
        self.trip(LOG_EVENT)
        return self.log

    def wait_for_own_name(self):
        """What the Pi's own name answers GET /api/pi with, once it has it again."""
        self.trip(OWN_NAME_EVENT)
        if self.answers_as != OWN_NAME:
            raise first_start.FirstStartFailed("%s did not answer GET /api/pi within 120 s" % OWN_HOST)
        return {first_start.MODEL_MEMBER: MODEL}

    def sign_in_as_own_name(self):
        """Signs in under the Pi's own name."""
        self.trip(OWN_SIGN_IN_EVENT)


class CheckTestCase(unittest.TestCase):
    """A test of the check's sequence on a FakePi: PI, and NOTES, the lines the check says."""

    def setUp(self):
        self.pi = FakePi()
        self.notes = []

    def execute(self, pi=None):
        """What first_start.run() returns for PI, the test's own where None."""
        return first_start.run(self.pi if pi is None else pi, checks.setting_value, self.notes.append)

    def after_restore(self, pi=None):
        """Asserts that PI, the test's own where None, holds its original files again and answers to its own name, and
        that the restore started it again and signed in under that name."""
        pi = self.pi if pi is None else pi
        self.assertEqual(pi.card, ORIGINAL_FILES)
        self.assertEqual(pi.answers_as, OWN_NAME)
        self.assertEqual(pi.events[-2:], [OWN_NAME_EVENT, OWN_SIGN_IN_EVENT])
        self.assertGreaterEqual(pi.boots, 1)

    def only_reads(self, pi=None):
        """Asserts that PI, the test's own where None, was only read from and not started."""
        pi = self.pi if pi is None else pi
        self.assertTrue(all(event.startswith("read ") or event == MODEL_EVENT for event in pi.events), pi.events)
        self.assertEqual(pi.boots, 0)


class SuccessTest(CheckTestCase):
    def test_a_pi_that_takes_the_name_from_user_data_passes_and_gets_its_files_back(self):
        result = self.execute()
        self.assertIn(TEST_NAME, result)
        self.assertIn(TEST_HOST, result)
        self.assertIn('"%s"' % first_start.FIRST_START_LINE_FORMAT % TEST_NAME, result)
        self.assertIn(MODEL, result)
        self.after_restore()

    def test_the_card_holds_what_the_first_start_needs_when_the_pi_starts(self):
        self.execute()
        first = self.pi.at_restart[0]
        self.assertEqual(first[first_start.CMDLINE_FILE], CHECK_CMDLINE)
        self.assertEqual(first[first_start.USER_DATA_FILE], CHECK_USER_DATA)
        self.assertNotIn(first_start.NETWORK_CONFIG_FILE, first)
        self.assertNotIn(first_start.SETTINGS_FILE, first)

    def test_the_files_are_read_first_then_changed_in_order_then_the_pi_starts_and_the_name_is_asked_for(self):
        self.execute()
        events = self.pi.events
        changes = [WRITE_EVENT % first_start.CMDLINE_FILE, REMOVE_EVENT % first_start.NETWORK_CONFIG_FILE,
                   WRITE_EVENT % first_start.USER_DATA_FILE, REMOVE_EVENT % first_start.SETTINGS_FILE]
        reads = [READ_EVENT % file_name for file_name in first_start.FIRST_START_FILES]
        self.assertEqual(events[:len(reads)], reads)
        self.assertEqual(events[len(reads):len(reads) + 1 + len(changes)], [MODEL_EVENT] + changes)
        first_restart = events.index(RESTART_EVENT)
        self.assertEqual(events[first_restart - 1], changes[-1])
        self.assertGreater(events.index(TEST_NAME_EVENT), first_restart)
        self.assertFalse(self.pi.asked_before_boot)

    def test_the_card_is_put_back_in_the_order_that_ends_the_first_start_state_first(self):
        self.execute()
        events = self.pi.events
        start = events.index(LOCATE_EVENT)
        puts = [event for event in events[start:] if event.startswith(("write ", "remove "))]
        self.assertEqual(puts, [WRITE_EVENT % first_start.SETTINGS_FILE, WRITE_EVENT % first_start.USER_DATA_FILE,
                                WRITE_EVENT % first_start.NETWORK_CONFIG_FILE, WRITE_EVENT % first_start.CMDLINE_FILE])

    def test_the_pi_is_started_twice_and_the_second_start_is_a_normal_one(self):
        self.execute()
        self.assertEqual(self.pi.boots, 2)
        self.assertEqual(self.pi.at_restart[1], ORIGINAL_FILES)

    def test_a_card_with_no_network_setting_gets_no_network_option(self):
        files = dict(ORIGINAL_FILES, **{first_start.SETTINGS_FILE: b"hostname=next4\n"})
        pi = FakePi(files)
        self.execute(pi)
        self.assertNotIn(b"network=", pi.at_restart[0][first_start.CMDLINE_FILE])

    def test_the_notes_say_the_steps_and_hold_no_file_content(self):
        self.execute()
        self.assertGreater(len(self.notes), 2)
        for word in SECRET_WORDS:
            self.assertFalse(any(word in note for note in self.notes), word)


class CommandLineTest(CheckTestCase):
    def test_a_hostname_option_at_the_start_in_the_middle_and_at_the_end_is_taken_out_and_the_rest_stays(self):
        for original in (b"hostname=old console=tty1 quiet\n", b"console=tty1 hostname=old quiet\n",
                         b"console=tty1 quiet hostname=old\n"):
            with self.subTest(original=original):
                pi = FakePi(dict(ORIGINAL_FILES, **{first_start.CMDLINE_FILE: original}))
                self.execute(pi)
                self.assertEqual(pi.at_restart[0][first_start.CMDLINE_FILE],
                                 b"console=tty1 quiet enable_logging=file network=wifi\n")
                self.assertEqual(pi.card, pi.card | ORIGINAL_FILES | {first_start.CMDLINE_FILE: original})

    def test_an_enable_logging_option_the_card_has_is_kept_as_it_is(self):
        original = b"console=tty1 enable_logging=console hostname=old\n"
        pi = FakePi(dict(ORIGINAL_FILES, **{first_start.CMDLINE_FILE: original}))
        self.execute(pi)
        self.assertEqual(pi.at_restart[0][first_start.CMDLINE_FILE],
                         b"console=tty1 enable_logging=console network=wifi\n")

    def test_a_card_with_no_command_line_gets_one_with_the_added_options_alone_and_loses_it_again(self):
        files = {name: content for name, content in ORIGINAL_FILES.items() if name != first_start.CMDLINE_FILE}
        pi = FakePi(files)
        self.execute(pi)
        self.assertEqual(pi.at_restart[0][first_start.CMDLINE_FILE], b"enable_logging=file network=wifi\n")
        self.assertEqual(pi.card, files)
        self.assertIn(REMOVE_EVENT % first_start.CMDLINE_FILE, pi.events)


class AbsentFilesTest(CheckTestCase):
    def test_a_card_with_no_user_data_and_no_network_config_gets_the_same_back(self):
        files = {name: content for name, content in ORIGINAL_FILES.items()
                 if name not in (first_start.USER_DATA_FILE, first_start.NETWORK_CONFIG_FILE)}
        pi = FakePi(files)
        self.execute(pi)
        self.assertEqual(pi.card, files)
        self.assertIn(REMOVE_EVENT % first_start.USER_DATA_FILE, pi.events[pi.events.index(LOCATE_EVENT):])
        self.assertNotIn(first_start.NETWORK_CONFIG_FILE, pi.at_restart[0])
        self.assertEqual(pi.at_restart[0][first_start.USER_DATA_FILE], CHECK_USER_DATA)

    def test_a_card_with_no_settings_file_is_refused_before_anything_changes(self):
        files = {name: content for name, content in ORIGINAL_FILES.items() if name != first_start.SETTINGS_FILE}
        pi = FakePi(files)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn(first_start.SETTINGS_FILE, str(raised.exception))
        self.assertIn("nothing on the card changed", str(raised.exception))
        self.only_reads(pi)
        self.assertEqual(pi.card, files)


class FailureTest(CheckTestCase):
    STEPS = (
        WRITE_EVENT % first_start.CMDLINE_FILE,
        REMOVE_EVENT % first_start.NETWORK_CONFIG_FILE,
        WRITE_EVENT % first_start.USER_DATA_FILE,
        REMOVE_EVENT % first_start.SETTINGS_FILE,
        RESTART_EVENT,
        TEST_NAME_EVENT,
        TEST_SIGN_IN_EVENT,
        LOG_EVENT,
    )

    def test_every_step_from_the_first_change_on_that_fails_leaves_all_four_files_as_they_were(self):
        for step in self.STEPS:
            with self.subTest(step=step):
                pi = FakePi()
                pi.fail(step, testloop.TestLoopError("the step failed"))
                with self.assertRaises(testloop.TestLoopError) as raised:
                    self.execute(pi)
                self.assertIn("the step failed", str(raised.exception))
                self.after_restore(pi)

    def test_a_settings_file_that_reads_back_wrongly_after_the_start_is_put_back_too(self):
        pi = FakePi()
        pi.fail(READ_EVENT % first_start.SETTINGS_FILE, testloop.TestLoopError("the read failed"), after=1)
        with self.assertRaises(testloop.TestLoopError):
            self.execute(pi)
        self.after_restore(pi)

    def test_a_keyboard_interrupt_at_any_step_from_the_first_change_on_puts_the_files_back_too(self):
        for step in self.STEPS:
            with self.subTest(step=step):
                pi = FakePi()
                pi.fail(step, KeyboardInterrupt())
                with self.assertRaises(KeyboardInterrupt):
                    self.execute(pi)
                self.after_restore(pi)

    def test_a_test_name_that_never_answers_fails_with_its_host_and_the_files_come_back(self):
        pi = FakePi(takes_name=False)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn(TEST_HOST, str(raised.exception))
        self.after_restore(pi)

    def test_the_failures_a_verification_finds_are_all_named(self):
        pi = FakePi(logs_line=False, answered_model=OTHER_MODEL)
        pi.fail(TEST_SIGN_IN_EVENT, testloop.TestLoopError("the password was refused"))
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        text = str(raised.exception)
        for part in ("another model", "the password was refused", "the log since the start has no line"):
            self.assertIn(part, text)
        self.after_restore(pi)

    def test_a_settings_file_that_cannot_be_read_after_the_start_fails_with_the_reason(self):
        pi = FakePi()
        pi.fail(READ_EVENT % first_start.SETTINGS_FILE, testloop.TestLoopError("the file could not be read"), after=1)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("could not be read", str(raised.exception))

    def test_a_settings_file_that_holds_another_hostname_fails(self):
        pi = FakePi()
        original_restart = pi.restart

        def restart():
            """Starts the Pi, whose settings file then names another hostname."""
            original_restart()
            if pi.boots == 1:
                pi.card[first_start.SETTINGS_FILE] = b"hostname=somebody-else\n"

        pi.restart = restart
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("%s does not hold %s=%s" % (first_start.SETTINGS_FILE, first_start.HOSTNAME_SETTING, TEST_NAME),
                      str(raised.exception))
        self.after_restore(pi)

    def test_a_log_without_the_line_quotes_the_lines_the_kernel_logged_about_the_name(self):
        pi = FakePi(logs_line=False)
        pi.log = KERNEL_BANNER
        original_restart = pi.restart

        def restart():
            """Starts the Pi, whose log then holds another line about its name."""
            original_restart()
            pi.log += "Wi-Fi: the Pi is called somebody else\n"

        pi.restart = restart
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("the Pi is called somebody else", str(raised.exception))

    def test_no_message_holds_what_a_file_holds(self):
        pi = FakePi(takes_name=False)
        pi.fail(WRITE_EVENT % first_start.SETTINGS_FILE, testloop.TestLoopError("the write failed"), times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        for word in SECRET_WORDS:
            self.assertNotIn(word, str(raised.exception))
            self.assertFalse(any(word in note for note in self.notes), word)


class RestoreFailureTest(CheckTestCase):
    def test_a_file_that_cannot_be_put_back_is_named_and_the_others_come_back(self):
        # The writes of the check itself come first for the two files it writes; the other two are only written back.
        writes_before_restore = {first_start.CMDLINE_FILE: 1, first_start.USER_DATA_FILE: 1,
                                 first_start.NETWORK_CONFIG_FILE: 0, first_start.SETTINGS_FILE: 0}
        for file_name in first_start.FIRST_START_FILES:
            with self.subTest(file=file_name):
                pi = FakePi()
                pi.fail(WRITE_EVENT % file_name, testloop.TestLoopError("the write was refused"),
                        after=writes_before_restore[file_name], times=None)
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    self.execute(pi)
                self.assertIn("%s could not be put back" % file_name, str(raised.exception))
                for other in first_start.FIRST_START_FILES:
                    if other != file_name:
                        self.assertEqual(pi.card.get(other), ORIGINAL_FILES[other], other)

    def test_a_file_that_was_absent_and_cannot_be_removed_is_named_too(self):
        files = {name: content for name, content in ORIGINAL_FILES.items() if name != first_start.USER_DATA_FILE}
        pi = FakePi(files)
        pi.fail(REMOVE_EVENT % first_start.USER_DATA_FILE, testloop.TestLoopError("the removal was refused"),
                times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("%s could not be put back" % first_start.USER_DATA_FILE, str(raised.exception))

    def test_a_failure_before_the_restore_is_said_beside_the_files_that_did_not_come_back(self):
        pi = FakePi()
        pi.fail(RESTART_EVENT, testloop.TestLoopError("the first start failed"))
        pi.fail(WRITE_EVENT % first_start.CMDLINE_FILE, testloop.TestLoopError("the write was refused"), after=1,
                times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        text = str(raised.exception)
        self.assertIn("%s could not be put back" % first_start.CMDLINE_FILE, text)
        self.assertIn("before that: the first start failed", text)

    def test_a_pi_that_cannot_be_found_for_the_restore_changes_nothing_and_names_all_four_files(self):
        pi = FakePi()
        pi.fail(LOCATE_EVENT, first_start.FirstStartFailed("the Pi answered nowhere"), times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        text = str(raised.exception)
        for file_name in first_start.FIRST_START_FILES:
            self.assertIn("%s could not be put back" % file_name, text)
        self.assertIn("the Pi answered nowhere", text)
        self.assertEqual(pi.events[pi.events.index(LOCATE_EVENT):], [LOCATE_EVENT])

    def test_a_restart_that_fails_after_the_files_are_back_fails_the_check_and_writes_nothing_more(self):
        pi = FakePi()
        pi.fail(RESTART_EVENT, testloop.TestLoopError("the restart failed"), after=1, times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("the restart failed", str(raised.exception))
        self.assertEqual(pi.card.get(first_start.CMDLINE_FILE), ORIGINAL_CMDLINE)

    def test_a_settings_file_the_kernel_rewrites_at_the_start_fails_the_read_back(self):
        pi = FakePi()
        pi.rewrites_at_start = b"hostname=imager-next4\n"
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("%s on the card is not as it was" % first_start.SETTINGS_FILE, str(raised.exception))

    def test_an_own_name_that_does_not_answer_after_the_restore_fails_the_check(self):
        pi = FakePi()
        pi.fail(OWN_NAME_EVENT, first_start.FirstStartFailed("the own name did not answer"), times=None)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("the own name did not answer", str(raised.exception))
        self.assertEqual(pi.card, ORIGINAL_FILES)

    def test_a_sign_in_that_fails_after_the_restore_fails_the_check(self):
        pi = FakePi()
        pi.fail(OWN_SIGN_IN_EVENT, testloop.TestLoopError("the password was refused"))
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn("signing in under the Pi's own name", str(raised.exception))

    def test_a_lease_lost_during_the_restore_is_a_problem_of_the_restore_and_does_not_stop_the_other_steps(self):
        pi = FakePi()
        pi.fail(WRITE_EVENT % first_start.SETTINGS_FILE, testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease is gone"),
                after=0, times=None)
        with self.assertRaises(first_start.FirstStartFailed):
            self.execute(pi)
        self.assertEqual(pi.card.get(first_start.USER_DATA_FILE), ORIGINAL_USER_DATA)


class ReleaseBuildTest(CheckTestCase):
    def test_a_release_build_changes_nothing_and_the_error_names_the_test_build(self):
        pi = FakePi(release_build=True)
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        text = str(raised.exception)
        self.assertIn(testloop.TEST_BUILD_COMMAND, text)
        self.assertIn(first_start.FIRST_START_FILE_ROUTE, text)
        self.assertIn("nothing on the card changed", text)
        self.only_reads(pi)
        self.assertEqual(pi.card, ORIGINAL_FILES)

    def test_any_other_failure_of_a_read_stops_before_anything_changes(self):
        for failure in (testloop.NoAnswer("GET: the connection was reset"),
                        testloop.Refused("GET", "/api/test/first-start-file", UNAVAILABLE, '{"reason":"card.refused"}')):
            with self.subTest(failure=type(failure).__name__):
                pi = FakePi()
                pi.fail(READ_EVENT % first_start.USER_DATA_FILE, failure)
                with self.assertRaises(first_start.FirstStartFailed):
                    self.execute(pi)
                self.only_reads(pi)

    def test_a_file_the_route_would_not_take_back_stops_the_check_before_anything_changes(self):
        pi = FakePi(dict(ORIGINAL_FILES, **{first_start.NETWORK_CONFIG_FILE: b"x" * (first_start.FILE_BYTES_MAX + 1)}))
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertIn(first_start.NETWORK_CONFIG_FILE, str(raised.exception))
        self.assertIn("nothing on the card changed", str(raised.exception))
        self.only_reads(pi)

    def test_a_file_of_the_most_bytes_the_route_takes_is_taken(self):
        pi = FakePi(dict(ORIGINAL_FILES, **{first_start.NETWORK_CONFIG_FILE: b"x" * first_start.FILE_BYTES_MAX}))
        self.execute(pi)
        self.assertEqual(len(pi.card[first_start.NETWORK_CONFIG_FILE]), first_start.FILE_BYTES_MAX)

    def test_a_command_line_of_several_lines_stops_the_check_before_anything_changes_and_is_not_quoted(self):
        pi = FakePi(dict(ORIGINAL_FILES, **{first_start.CMDLINE_FILE: b"hunter2-secret\nsecond\n"}))
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.execute(pi)
        self.assertNotIn("hunter2-secret", str(raised.exception))
        self.assertIn(first_start.CMDLINE_FILE, str(raised.exception))
        self.only_reads(pi)


class NameTest(unittest.TestCase):
    def test_the_test_name_is_the_prefix_and_the_pis_own_name(self):
        self.assertEqual(first_start.choose_test_name(OWN_NAME), TEST_NAME)

    def test_every_test_pi_gets_a_hostname_that_differs_from_its_own(self):
        for name in pilock.HOSTS:
            with self.subTest(pi=name):
                chosen = first_start.choose_test_name(name)
                self.assertNotEqual(chosen, name)
                self.assertIsNotNone(first_start.HOSTNAME_PATTERN.fullmatch(chosen))

    def test_a_name_that_is_no_hostname_is_refused(self):
        for name in ("a" * 30, "", "next_4", "next 4"):
            with self.subTest(name=name):
                with self.assertRaises(first_start.FirstStartFailed):
                    first_start.choose_test_name(name)

    def test_the_hostname_rule_is_two_to_thirty_letters_digits_and_hyphens_with_no_hyphen_at_either_end(self):
        pattern = first_start.HOSTNAME_PATTERN
        for name in ("ab", "a-b", "a" * 30, "A1-b2"):
            self.assertIsNotNone(pattern.fullmatch(name), name)
        for name in ("a", "a" * 31, "-ab", "ab-", "a b", "a.b", "a_b", ""):
            self.assertIsNone(pattern.fullmatch(name), name)

    def test_the_pi_is_named_by_the_first_label_of_the_host_it_is_given(self):
        self.assertEqual(first_start.own_name_of(OWN_HOST), OWN_NAME)
        self.assertEqual(first_start.own_name_of("next4.fritz.box:8810"), OWN_NAME)

    def test_a_host_that_names_no_test_pi_is_refused(self):
        for host in ("192.168.178.44", "other.fritz.box"):
            with self.subTest(host=host):
                with self.assertRaises(first_start.FirstStartFailed):
                    first_start.own_name_of(host)

    def test_the_test_host_is_the_test_name_with_the_domain_of_the_host_given(self):
        self.assertEqual(first_start.host_with_name(OWN_HOST, TEST_NAME), TEST_HOST)
        self.assertEqual(first_start.host_with_name("next4.fritz.box:8810", TEST_NAME), TEST_HOST + ":8810")
        self.assertEqual(first_start.host_with_name("next4.home.example.net", TEST_NAME),
                         "imager-next4.home.example.net")

    def test_a_host_without_a_domain_is_refused_as_the_router_answers_for_no_name_of_it(self):
        for host in ("next4", "next4.", "next4:8810"):
            with self.subTest(host=host):
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    first_start.host_with_name(host, TEST_NAME)
                self.assertIn("no domain", str(raised.exception))

    def test_a_local_name_is_refused_as_the_pi_answers_it_itself(self):
        for host in ("next4.local", "next4.fritz.local", "next4.local:8810"):
            with self.subTest(host=host):
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    first_start.host_with_name(host, TEST_NAME)
                self.assertIn(".local", str(raised.exception))

    def test_the_label_the_address_is_kept_under_names_the_pi(self):
        self.assertEqual(first_start.address_label(OWN_NAME), ADDRESS_LABEL)
        self.assertEqual(first_start.own_name_of(ADDRESS_LABEL), OWN_NAME)

    def test_no_name_in_a_request_is_an_address(self):
        for host in (ADDRESS_LABEL, TEST_HOST, OWN_HOST):
            self.assertIsNone(re.fullmatch(r"[0-9.]+(:[0-9]+)?", host))


class UserDataTest(unittest.TestCase):
    def test_user_data_is_what_imager_writes_for_the_name(self):
        self.assertEqual(first_start.user_data_for(TEST_NAME), CHECK_USER_DATA)

    def test_every_line_ends_with_a_newline_and_the_file_is_ascii(self):
        text = first_start.user_data_for(TEST_NAME)
        self.assertTrue(text.endswith(b"\n"))
        self.assertEqual(text.splitlines()[0], b"#cloud-config")
        self.assertEqual(len(text.splitlines()), 3)
        text.decode("ascii")


class CommandLineMakingTest(unittest.TestCase):
    CASES = (
        ("hostname at the start", b"hostname=old console=tty1 quiet\n", None,
         b"console=tty1 quiet enable_logging=file\n"),
        ("hostname in the middle", b"console=tty1 hostname=old quiet\n", None,
         b"console=tty1 quiet enable_logging=file\n"),
        ("hostname at the end", b"console=tty1 quiet hostname=old\n", None,
         b"console=tty1 quiet enable_logging=file\n"),
        ("hostname alone", b"hostname=old\n", None, b"enable_logging=file\n"),
        ("two hostname options", b"hostname=a hostname=b console=tty1\n", None, b"console=tty1 enable_logging=file\n"),
        ("no hostname", b"console=tty1 quiet\n", None, b"console=tty1 quiet enable_logging=file\n"),
        ("an option that only ends in hostname", b"myhostname=x console=tty1\n", None,
         b"myhostname=x console=tty1 enable_logging=file\n"),
        ("enable_logging with another value", b"console=tty1 enable_logging=console\n", None,
         b"console=tty1 enable_logging=console\n"),
        ("enable_logging and a network", b"console=tty1 enable_logging=console\n", "wifi",
         b"console=tty1 enable_logging=console network=wifi\n"),
        ("a network option already there", b"console=tty1 network=ethernet\n", "wifi",
         b"console=tty1 network=ethernet enable_logging=file\n"),
        ("a network to add", b"console=tty1\n", "wifi", b"console=tty1 enable_logging=file network=wifi\n"),
        ("an empty network", b"console=tty1\n", "", b"console=tty1 enable_logging=file\n"),
        ("no final newline", b"console=tty1 hostname=a", None, b"console=tty1 enable_logging=file"),
        ("a carriage return and a newline", b"console=tty1 hostname=a\r\n", None,
         b"console=tty1 enable_logging=file\r\n"),
        ("blanks at the end", b"console=tty1 hostname=a \n", None, b"console=tty1 enable_logging=file \n"),
        ("a tab between options", b"a\tb hostname=x\n", None, b"a\tb enable_logging=file\n"),
        ("blanks at the start", b"  console=tty1\n", None, b"  console=tty1 enable_logging=file\n"),
        ("an empty file", b"", None, b"enable_logging=file"),
        ("no file", first_start.ABSENT, None, b"enable_logging=file\n"),
        ("no file and a network", first_start.ABSENT, "wifi", b"enable_logging=file network=wifi\n"),
    )

    def test_each_command_line_is_made_as_planned(self):
        for label, original, network, expected in self.CASES:
            with self.subTest(case=label):
                self.assertEqual(first_start.cmdline_for(original, network), expected)

    def test_the_options_that_stay_keep_their_bytes_in_order(self):
        original = b"console=serial0,115200 hostname=old root=PARTUUID=0a1b2c3d-02 rootfstype=ext4 quiet\n"
        made = first_start.cmdline_for(original, None)
        self.assertEqual(made.split(),
                         [option for option in original.split() if not option.startswith(b"hostname=")]
                         + [b"enable_logging=file"])

    def test_a_command_line_of_several_lines_is_refused_without_quoting_it(self):
        for original in (b"zzsecret\nzzmore\n", b"zzsecret\r\nzzmore\r\n", b"zzsecret\n\nzzmore"):
            with self.subTest(original=original):
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    first_start.cmdline_for(original, None)
                self.assertNotIn("zz", str(raised.exception))


class PlanTest(unittest.TestCase):
    def test_the_changes_are_the_command_line_the_network_config_removed_the_user_data_and_the_settings_removed(self):
        self.assertEqual(first_start.planned_changes(ORIGINAL_FILES, TEST_NAME, "wifi"), [
            (first_start.CMDLINE_FILE, CHECK_CMDLINE),
            (first_start.NETWORK_CONFIG_FILE, None),
            (first_start.USER_DATA_FILE, CHECK_USER_DATA),
            (first_start.SETTINGS_FILE, None),
        ])

    def test_a_network_config_the_card_does_not_hold_is_not_removed(self):
        files = dict(ORIGINAL_FILES, **{first_start.NETWORK_CONFIG_FILE: first_start.ABSENT})
        changes = first_start.planned_changes(files, TEST_NAME, None)
        self.assertEqual([name for name, _ in changes],
                         [first_start.CMDLINE_FILE, first_start.USER_DATA_FILE, first_start.SETTINGS_FILE])

    def test_a_file_longer_than_the_route_takes_is_refused_with_its_name_and_not_its_content(self):
        for file_name in first_start.FIRST_START_FILES:
            with self.subTest(file=file_name):
                files = dict(ORIGINAL_FILES, **{file_name: b"hunter2-secret" * first_start.FILE_BYTES_MAX})
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    first_start.planned_changes(files, TEST_NAME, None)
                self.assertIn(file_name, str(raised.exception))
                self.assertNotIn("hunter2-secret", str(raised.exception))

    def test_the_restore_plan_puts_the_files_back_in_the_restore_order_and_removes_the_absent_ones(self):
        files = dict(ORIGINAL_FILES, **{first_start.USER_DATA_FILE: first_start.ABSENT})
        self.assertEqual(first_start.restore_plan(files), [
            (first_start.SETTINGS_FILE, ORIGINAL_SETTINGS),
            (first_start.USER_DATA_FILE, first_start.ABSENT),
            (first_start.NETWORK_CONFIG_FILE, ORIGINAL_NETWORK_CONFIG),
            (first_start.CMDLINE_FILE, ORIGINAL_CMDLINE),
        ])

    def test_the_files_that_differ_are_named_in_the_restore_order(self):
        found = dict(ORIGINAL_FILES, **{first_start.CMDLINE_FILE: b"other\n", first_start.SETTINGS_FILE: first_start.ABSENT})
        self.assertEqual(first_start.files_differing(ORIGINAL_FILES, found),
                         [first_start.SETTINGS_FILE, first_start.CMDLINE_FILE])
        self.assertEqual(first_start.files_differing(ORIGINAL_FILES, ORIGINAL_FILES), [])

    def test_the_restore_order_and_the_change_order_hold_the_same_files(self):
        self.assertEqual(sorted(first_start.RESTORE_ORDER), sorted(first_start.FIRST_START_FILES))
        self.assertEqual(first_start.FIRST_START_FILES[-1], first_start.SETTINGS_FILE)
        self.assertEqual(first_start.RESTORE_ORDER[0], first_start.SETTINGS_FILE)


class SmallFunctionTest(unittest.TestCase):
    def test_the_query_names_the_file(self):
        self.assertEqual(first_start.file_query(first_start.FIRST_START_FILE_ROUTE, "user-data"),
                         "/api/test/first-start-file?name=user-data")
        self.assertEqual(first_start.file_query(first_start.REMOVE_FIRST_START_FILE_ROUTE, "cmdline.txt"),
                         "/api/test/remove-first-start-file?name=cmdline.txt")

    def test_a_failure_says_its_message_or_its_type(self):
        self.assertEqual(first_start.failure_text(testloop.TestLoopError("a message")), "a message")
        self.assertEqual(first_start.failure_text(KeyboardInterrupt()), "KeyboardInterrupt")

    def test_at_most_three_hostname_lines_are_quoted(self):
        log = "".join("line %d: the Pi is called x%d\n" % (number, number) for number in range(5)) + "other\n"
        quoted = first_start.hostname_lines(log)
        self.assertEqual(len(quoted), first_start.HOSTNAME_LINES_QUOTED)
        self.assertEqual(quoted[0], "line 0: the Pi is called x0")

    def test_an_answer_that_is_not_ok_is_refused_by_name_and_without_its_body(self):
        for body in (b'{"ok":false}', b"not json", b"[]", b'{"ok":"yes"}', b""):
            with self.subTest(body=body):
                with self.assertRaises(first_start.FirstStartFailed) as raised:
                    first_start.CardPi.require_ok("user-data", body)
                self.assertIn("user-data", str(raised.exception))
        first_start.CardPi.require_ok("user-data", b'{"ok":true}')


class CardPiTest(unittest.TestCase):
    """CardPi's requests and tables, with testloop's requests played by stand-ins."""

    def setUp(self):
        self.restarted = []
        self.pi = first_start.CardPi(OWN_HOST, self.restarted.append)
        for table in (testloop.ALIASES, testloop.FIXED_ADDRESSES, testloop.SESSIONS, testloop.ANSWERING):
            table.clear()
            self.addCleanup(table.clear)

    def patch(self, name, *arguments, **named):
        """Gives testloop's NAME a stand-in for the rest of the test and returns it."""
        patched = unittest.mock.patch.object(testloop, name, *arguments, **named)
        stand_in = patched.start()
        self.addCleanup(patched.stop)
        return stand_in

    def test_the_names_are_built_when_the_pi_is_made_and_nothing_is_asked_for_then(self):
        self.assertEqual((self.pi.own_name, self.pi.test_name, self.pi.test_host, self.pi.address_host),
                         (OWN_NAME, TEST_NAME, TEST_HOST, ADDRESS_LABEL))
        self.assertEqual(self.pi.current, ADDRESS_LABEL)

    def test_the_cm4_uses_its_own_name_on_the_card_and_next4_only_for_the_lease(self):
        pi = first_start.CardPi("nextcm4.fritz.box", self.restarted.append)
        self.assertEqual((pi.own_name, pi.test_host), ("nextcm4", "imager-nextcm4.fritz.box"))
        self.patch("answering_address", return_value=KEPT_ADDRESS)
        with pi:
            for host in (pi.address_host, pi.test_host):
                self.assertEqual(testloop.leased_host(host), pi.own_host)
                self.assertEqual(pilock.pi_name(testloop.leased_host(host)), "next4")

    def test_a_host_the_check_cannot_use_is_refused_when_the_pi_is_made(self):
        for host in ("next4", "next4.local", "192.168.178.44", "other.fritz.box"):
            with self.subTest(host=host):
                with self.assertRaises(first_start.FirstStartFailed):
                    first_start.CardPi(host, self.restarted.append)

    def test_a_block_keeps_the_address_and_lets_the_other_hosts_stand_for_the_own_host(self):
        answering = self.patch("answering_address", return_value=KEPT_ADDRESS)
        with self.pi:
            answering.assert_called_once_with(OWN_HOST)
            self.assertEqual(testloop.FIXED_ADDRESSES, {ADDRESS_LABEL: KEPT_ADDRESS})
            self.assertEqual(testloop.ALIASES, {ADDRESS_LABEL: OWN_HOST, TEST_HOST: OWN_HOST})
            self.assertEqual(testloop.leased_host(TEST_HOST), OWN_HOST)

    def test_leaving_the_block_forgets_the_tables_the_sessions_and_the_answering_addresses_of_both_hosts(self):
        self.patch("answering_address", return_value=KEPT_ADDRESS)
        with self.pi:
            for host in (ADDRESS_LABEL, TEST_HOST):
                testloop.SESSIONS[host] = "cookie"
                testloop.ANSWERING[host] = KEPT_ADDRESS
            testloop.SESSIONS[OWN_HOST] = "own cookie"
        self.assertEqual((testloop.ALIASES, testloop.FIXED_ADDRESSES, testloop.ANSWERING), ({}, {}, {}))
        self.assertEqual(testloop.SESSIONS, {OWN_HOST: "own cookie"})

    def test_leaving_the_block_through_a_failure_forgets_them_too(self):
        self.patch("answering_address", return_value=KEPT_ADDRESS)
        with self.assertRaises(KeyboardInterrupt):
            with self.pi:
                raise KeyboardInterrupt()
        self.assertEqual((testloop.ALIASES, testloop.FIXED_ADDRESSES), ({}, {}))

    def test_a_pi_that_gives_no_address_fails_before_anything_is_registered(self):
        self.patch("answering_address", side_effect=OSError("no address of next4.fritz.box takes a connection"))
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            with self.pi:
                self.fail("the block ran")
        self.assertIn(OWN_HOST, str(raised.exception))
        self.assertEqual((testloop.ALIASES, testloop.FIXED_ADDRESSES), ({}, {}))

    def test_a_file_the_card_holds_is_read_through_the_label_with_its_name_in_the_query(self):
        request = self.patch("request", return_value=b"#cloud-config\n")
        self.assertEqual(self.pi.read_file("user-data"), b"#cloud-config\n")
        request.assert_called_once_with(ADDRESS_LABEL, "/api/test/first-start-file?name=user-data")

    def test_a_file_the_card_does_not_hold_reads_as_absent(self):
        self.patch("request", side_effect=testloop.Refused("GET", "/api/test/first-start-file", NOT_FOUND, NO_FILE_BODY))
        self.assertIs(self.pi.read_file("user-data"), first_start.ABSENT)

    def test_a_refusal_for_another_reason_is_not_an_absent_file(self):
        for status, body in ((NOT_FOUND, NOT_FOUND_BODY), (UNAVAILABLE, NO_FILE_BODY)):
            with self.subTest(status=status):
                self.patch("request", side_effect=testloop.Refused("GET", "/api/test/first-start-file", status, body))
                with self.assertRaises(testloop.Refused):
                    self.pi.read_file("user-data")

    def test_a_file_is_written_with_its_bytes_as_the_body_and_the_request_may_be_sent_again(self):
        request = self.patch("request", return_value=b'{"ok":true}')
        self.pi.write_file("user-data", CHECK_USER_DATA)
        request.assert_called_once_with(ADDRESS_LABEL, "/api/test/first-start-file?name=user-data", CHECK_USER_DATA,
                                       "POST", repeatable=True)

    def test_a_file_is_removed_with_an_empty_body_and_the_request_may_be_sent_again(self):
        request = self.patch("request", return_value=b'{"ok":true}')
        self.pi.remove_file("previously.cfg")
        request.assert_called_once_with(ADDRESS_LABEL, "/api/test/remove-first-start-file?name=previously.cfg", b"",
                                        "POST", repeatable=True)

    def test_an_answer_that_is_not_ok_fails_the_write_and_the_removal(self):
        self.patch("request", return_value=b'{"ok":false}')
        with self.assertRaises(first_start.FirstStartFailed):
            self.pi.write_file("user-data", CHECK_USER_DATA)
        with self.assertRaises(first_start.FirstStartFailed):
            self.pi.remove_file("user-data")

    def test_the_model_is_asked_of_the_own_host(self):
        exchange = self.patch("exchange", return_value=(('{"model":"%s"}' % MODEL).encode("utf-8"), {}))
        self.assertEqual(self.pi.model(), MODEL)
        self.assertEqual(exchange.call_args.args[:2], (OWN_HOST, "/api/pi"))

    def test_the_pi_is_started_again_through_the_host_the_requests_go_to(self):
        self.pi.restart()
        self.pi.current = TEST_HOST
        self.pi.restart()
        self.assertEqual(self.restarted, [ADDRESS_LABEL, TEST_HOST])

    def test_an_answer_is_read_once_and_only_a_json_object_counts(self):
        for body, expected in ((b'{"model":"x"}', {"model": "x"}), (b"not json", None), (b"[]", None)):
            with self.subTest(body=body):
                exchange = self.patch("exchange", return_value=(body, {}))
                self.assertEqual(first_start.CardPi.answer_of(OWN_HOST), expected)
                self.assertIs(exchange.call_args.kwargs["repeatable"], False)

    def test_no_answer_and_a_refusal_are_no_answer(self):
        for failure in (testloop.NoAnswer("reset"), testloop.Refused("GET", "/api/pi", UNAVAILABLE, "")):
            with self.subTest(failure=type(failure).__name__):
                self.patch("exchange", side_effect=failure)
                self.assertIsNone(first_start.CardPi.answer_of(OWN_HOST))

    def test_a_lost_lease_is_not_no_answer(self):
        self.patch("exchange", side_effect=testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease is gone"))
        with self.assertRaises(testloop.NoLease):
            first_start.CardPi.answer_of(OWN_HOST)


class WaitTest(unittest.TestCase):
    """The polls of CardPi, with the answers played and the waits shortened."""

    def setUp(self):
        self.pi = first_start.CardPi(OWN_HOST, lambda host: None)
        self.probed = []
        for name, value in (("NAME_POLL_SECONDS", NO_POLL_SECONDS), ("NAME_WAIT_SECONDS", QUICK_WAIT_SECONDS),
                            ("LOCATE_WAIT_SECONDS", QUICK_WAIT_SECONDS)):
            patched = unittest.mock.patch.object(first_start, name, value)
            patched.start()
            self.addCleanup(patched.stop)

    def answering(self, **answers):
        """Has answer_of() give ANSWERS, a dict of the answer each host gives in the order it is asked, and record what is
        asked in PROBED. A host with no entry gives none."""
        queues = {host: list(answer) for host, answer in answers.items()}

        def answer_of(host):
            """The next answer of HOST, None where it has none left or none at all."""
            self.probed.append(host)
            queue = queues.get(host, [])
            return queue.pop(0) if queue else None

        patched = unittest.mock.patch.object(first_start.CardPi, "answer_of", staticmethod(answer_of))
        patched.start()
        self.addCleanup(patched.stop)

    def test_the_address_is_tried_first_and_where_it_answers_nothing_else_is_asked(self):
        self.answering(**{ADDRESS_LABEL: [{}]})
        self.pi.locate()
        self.assertEqual((self.pi.current, self.probed), (ADDRESS_LABEL, [ADDRESS_LABEL]))

    def test_the_own_name_comes_before_the_test_name(self):
        self.answering(**{OWN_HOST: [{}], TEST_HOST: [{}]})
        self.pi.locate()
        self.assertEqual((self.pi.current, self.probed), (OWN_HOST, [ADDRESS_LABEL, OWN_HOST]))

    def test_the_test_name_is_asked_last_and_found_where_only_it_answers(self):
        self.answering(**{TEST_HOST: [{}]})
        self.pi.locate()
        self.assertEqual((self.pi.current, self.probed), (TEST_HOST, [ADDRESS_LABEL, OWN_HOST, TEST_HOST]))

    def test_a_pi_that_answers_nowhere_fails_with_all_three_hosts_named(self):
        self.answering()
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.pi.locate()
        self.assertIn(OWN_HOST, str(raised.exception))
        self.assertIn(TEST_HOST, str(raised.exception))
        self.assertGreater(len(self.probed), 3)

    def test_locating_never_asks_the_test_name_while_the_address_answers(self):
        self.answering(**{ADDRESS_LABEL: [{}, {}, {}]})
        for _ in range(3):
            self.pi.locate()
        self.assertNotIn(TEST_HOST, self.probed)

    def test_a_name_is_asked_again_until_it_answers(self):
        self.answering(**{TEST_HOST: [None, None, {"model": MODEL}]})
        self.assertEqual(self.pi.wait_for_test_name(), {"model": MODEL})
        self.assertEqual(self.probed, [TEST_HOST] * 3)

    def test_a_name_that_never_answers_fails_with_the_host_the_route_and_the_wait(self):
        self.answering()
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.pi.wait_for_test_name()
        text = str(raised.exception)
        self.assertIn(TEST_HOST, text)
        self.assertIn("GET /api/pi", text)
        self.assertIn("%d s" % first_start.NAME_WAIT_SECONDS, text)

    def test_the_own_name_is_waited_for_as_the_test_name_is(self):
        self.answering(**{OWN_HOST: [None, {"model": MODEL}]})
        self.assertEqual(self.pi.wait_for_own_name(), {"model": MODEL})


class SignInTest(unittest.TestCase):
    """Signing in under a host, with testloop's session functions played."""

    def setUp(self):
        self.pi = first_start.CardPi(OWN_HOST, lambda host: None)
        patches = {name: unittest.mock.patch.object(testloop, name)
                   for name in ("another_session", "signed_in", "sign_out")}
        for name, patched in patches.items():
            setattr(self, name, patched.start())
            self.addCleanup(patched.stop)
        self.another_session.return_value = "cookie"
        self.signed_in.return_value = True

    def test_the_session_is_opened_checked_and_ended(self):
        self.pi.sign_in_as_test_name()
        self.another_session.assert_called_once_with(TEST_HOST)
        self.signed_in.assert_called_once_with(TEST_HOST, "cookie")
        self.sign_out.assert_called_once_with(TEST_HOST, "cookie")

    def test_the_own_name_signs_in_under_the_own_host(self):
        self.pi.sign_in_as_own_name()
        self.another_session.assert_called_once_with(OWN_HOST)

    def test_a_session_the_admin_does_not_hold_fails_and_is_still_ended(self):
        self.signed_in.return_value = False
        with self.assertRaises(first_start.FirstStartFailed):
            self.pi.sign_in_as_test_name()
        self.sign_out.assert_called_once()

    def test_a_password_the_admin_refuses_fails(self):
        self.another_session.side_effect = testloop.Refused("POST", "/api/session", 403, '{"reason":"password.refused"}')
        with self.assertRaises(testloop.Refused):
            self.pi.sign_in_as_test_name()
        self.sign_out.assert_not_called()

    def test_a_session_that_cannot_be_ended_does_not_fail_the_sign_in(self):
        self.sign_out.side_effect = testloop.NoAnswer("the Pi is gone")
        self.pi.sign_in_as_test_name()

    def test_the_log_is_read_from_the_host_the_requests_go_to(self):
        with unittest.mock.patch.object(testloop, "log_since_start", return_value="the log") as read:
            self.assertEqual(self.pi.log_since_start(), "the log")
        read.assert_called_once_with(ADDRESS_LABEL)


class EntryTest(unittest.TestCase):
    def test_a_host_the_check_cannot_use_is_refused_before_the_pi_is_asked_for_anything(self):
        for host in ("next4.local", "next4"):
            with self.subTest(host=host):
                with unittest.mock.patch.object(testloop, "answering_address") as answering, \
                        self.assertRaises(first_start.FirstStartFailed):
                    first_start.check(host, lambda control: None, checks.setting_value, lambda line: None)
                answering.assert_not_called()

    def test_the_check_runs_its_sequence_on_the_pi_and_forgets_the_tables_after(self):
        with unittest.mock.patch.object(testloop, "answering_address", return_value=KEPT_ADDRESS), \
                unittest.mock.patch.object(first_start, "run", return_value="the line") as run:
            result = first_start.check(OWN_HOST, lambda control: None, checks.setting_value, lambda line: None)
        self.assertEqual(result, "the line")
        self.assertIsInstance(run.call_args.args[0], first_start.CardPi)
        self.assertEqual((testloop.ALIASES, testloop.FIXED_ADDRESSES), ({}, {}))


class SourceTest(unittest.TestCase):
    """The names the check uses are those of the kernel's sources, so a change there fails here."""

    def text_of(self, relative_path):
        """The text of the file at RELATIVE_PATH from the repository's root."""
        with open(os.path.join(testloop.ROOT, relative_path), encoding="utf-8") as source:
            return source.read()

    def test_the_routes_and_the_reason_are_those_of_the_test_build(self):
        text = self.text_of("interface/admin-test/test_routes.hpp")
        self.assertIn("`GET %s?%s`" % (first_start.FIRST_START_FILE_ROUTE, first_start.NAME_QUERY), text)
        self.assertIn("`POST %s?%s`" % (first_start.FIRST_START_FILE_ROUTE, first_start.NAME_QUERY), text)
        self.assertIn("`POST %s?%s`" % (first_start.REMOVE_FIRST_START_FILE_ROUTE, first_start.NAME_QUERY), text)
        self.assertIn("`%s`" % first_start.REASON_NO_FIRST_START_FILE, text)

    def test_the_most_bytes_a_file_may_hold_is_the_kernels(self):
        found = re.search(r"kFirstStartFileBytesMax = (\d+);", self.text_of("core/settings/first_start_files.hpp"))
        self.assertIsNotNone(found)
        self.assertEqual(int(found.group(1)), first_start.FILE_BYTES_MAX)

    def test_the_files_of_the_card_are_those_the_kernel_reads(self):
        text = self.text_of("core/settings/first_start_files.hpp")
        for file_name in (first_start.USER_DATA_FILE, first_start.NETWORK_CONFIG_FILE, first_start.CMDLINE_FILE):
            self.assertIn('"/%s"' % file_name, text)

    def test_the_settings_the_check_reads_are_the_kernels(self):
        text = self.text_of("core/settings/settings.h")
        self.assertIn('#define PRVSLY_SETTING_HOSTNAME "%s"' % first_start.HOSTNAME_SETTING, text)
        self.assertIn('#define PRVSLY_SETTING_NETWORK "%s"' % first_start.NETWORK_SETTING, text)

    def test_the_line_of_the_first_start_is_the_kernels(self):
        text = self.text_of("boards/raspberry-pi/admin/first_start_card.cpp")
        prefix = first_start.FIRST_START_LINE_FORMAT.replace("%s", "")
        self.assertIn('"%s"' % prefix, text)

    def test_the_admins_route_and_member_of_the_model_are_the_kernels(self):
        self.assertIn('"%s"' % first_start.PI_ROUTE, self.text_of("interface/admin-board/pi_routes.cpp"))
        self.assertIn('"%s"' % first_start.MODEL_MEMBER, self.text_of("interface/admin-board/shared_members.cpp"))


class RegistrationTest(unittest.TestCase):
    """The check is a check of checks.py that runs only where it is named."""

    def test_the_check_is_known_by_its_name_and_takes_the_session(self):
        self.assertIs(checks.SESSION_CHECKS["imager-hostname"], checks.check_imager_hostname)
        self.assertIn("imager-hostname", checks.ALL_CHECKS)
        self.assertEqual(list(checks.chosen_checks(["imager-hostname"])), ["imager-hostname"])

    def test_the_check_runs_only_where_it_is_named(self):
        self.assertNotIn("imager-hostname", checks.DEFAULT_CHECKS)
        self.assertNotIn("imager-hostname", checks.CHECKS)

    def test_the_check_is_described_in_the_head_of_checks_py(self):
        self.assertEqual(checks.__doc__.count("imager-hostname"), 3)
        self.assertGreater(checks.__doc__.count("    imager-hostname"), 0)

    def test_the_check_runs_first_start_with_the_restart_the_other_checks_use(self):
        with unittest.mock.patch.object(testloop, "status", return_value={"commit": "abc"}), \
                unittest.mock.patch.object(first_start, "check", return_value="the line") as run, \
                unittest.mock.patch.object(checks, "restart_pi") as restart:
            self.assertEqual(checks.check_imager_hostname(OWN_HOST, SESSION), "the line")
            host, restart_pi, read_setting, note = run.call_args.args
            self.assertEqual(host, OWN_HOST)
            self.assertIs(read_setting, checks.setting_value)
            self.assertIs(note, checks.note)
            restart_pi(ADDRESS_LABEL)
        restart.assert_called_once_with(ADDRESS_LABEL, SESSION, "abc", False)


if __name__ == "__main__":
    unittest.main()

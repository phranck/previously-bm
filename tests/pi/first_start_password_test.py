#!/usr/bin/env python3
"""Tests of tests/pi/first_start_password.py, the imager-password check, that need no Pi: the password and the line the
check takes from the host test, the user's lines Raspberry Pi Imager writes, the check's sequence run against a stand-in
for the Pi's first start (a kernel that takes the password, one that takes none, one that refuses it or takes any, each
step that fails, a KeyboardInterrupt, a password that cannot be given back), the stand-in's requests through testloop,
the parts of the check in checks.py (the password given back with the session, by a claim and by a sign-in, the wait
past a lockout, the timed sign-ins), and the check's registration in checks.py.

    python3 tests/pi/first_start_password_test.py

The Pi is played by FakePasswordPi, the FakePi of first_start_test.py with an admin that has a password, and by
stand-ins for testloop's requests. Only Python's standard library is needed besides (docs/adr/0008).
"""

import contextlib
import http
import os
import re
import tempfile
import unittest
import unittest.mock

import checks
import first_start
import first_start_password
import first_start_test
import testloop

from first_start_test import ADDRESS_LABEL, KEPT_ADDRESS, ORIGINAL_FILES, OWN_HOST, OWN_NAME, SECRET_WORDS, SESSION

# The password the stand-in's admin has at the start, the Pi's own, and one nobody gave it.
OWN_PASSWORD = "the test Pis' own password"
OTHER_PASSWORD = "somebody else's password"
# The password and the line the check reads from the host test, as the tests compare them with what the check writes.
PASSWORD, LINE = first_start_password.imager_password()
# What the stand-in's sign-ins measure, as the clauses of the check's line, and the memory it reports.
OWN_MEASURED = "5 sign-ins took 180 ms at the median"
MEASURED = "5 sign-ins took 210 ms at the median"
MEMORY = {"total_mb": 3791, "available_mb": 3300}
# The `user-data` the check writes for OWN_NAME, as Raspberry Pi Imager v2.1.0 writes a hostname and a user.
CHECK_USER_DATA = ('#cloud-config\nhostname: "next4"\nmanage_etc_hosts: true\nuser:\n  name: "imager"\n'
                   '  shell: /bin/bash\n  lock_passwd: false\n  passwd: "%s"\n' % LINE).encode("ascii")
# The kernel's line for a card whose password it does not take, which names no value.
NOT_TAKEN_LINE = "First start: the password in /user-data is no hash the admin checks, the admin shows its claim code"

# The events FakePasswordPi records besides FakePi's, which also name the steps a test makes it fail at.
OWN_SIGN_INS_EVENT = "timed sign-ins with the own password"
REMOVE_PASSWORD_EVENT = "remove the password"
CLAIMED_EVENT = "claimed"
CLAIM_CODE_EVENT = "claim code"
MEMORY_EVENT = "memory"
SIGN_INS_EVENT = "timed sign-ins"
REFUSES_EVENT = "refuses"
PASSWORD_BACK_EVENT = "own password back"

# The bodies the admin refuses a sign-in with, and a route it does not have.
REFUSED_BODY = '{"ok":false,"reason":"%s"}'
# The cookie of a session the stand-ins hand out, and the one a new password hands out.
COOKIE = "prvsly_session=kept"
NEW_COOKIE = "prvsly_session=new"


def refused(reason, status=http.HTTPStatus.FORBIDDEN):
    """The testloop.Refused of a sign-in the admin refuses with REASON."""
    return testloop.Refused("POST", testloop.SESSION_ROUTE, status, REFUSED_BODY % reason)


class FakePasswordPi(first_start_test.FakePi):
    """A stand-in for PasswordPi: first_start_test.FakePi with an admin whose password is ADMIN_PASSWORD, OWN_PASSWORD
    at first and None once its file is removed. A first start of a card without a password file takes the password
    whose line the card's `user-data` holds (TAKES_PASSWORD, False for a kernel that takes none, and GIVEN, the
    password it takes for the line, which a kernel that checks the line wrongly has other than PASSWORD) and logs the
    line of the first start. TAKES_ANY makes the admin sign in with every password."""

    def __init__(self, files=None):
        """A Pi whose card holds FILES, ORIGINAL_FILES where None, and whose admin has OWN_PASSWORD."""
        super().__init__(files)
        self.admin_password = OWN_PASSWORD
        self.takes_password = True
        self.given = PASSWORD
        self.takes_any = False
        self.backs = []

    def restart(self):
        """Starts the Pi again (FakePi.restart()), and at a first start of a card without a password file takes the
        password of the line in `user-data`, as the kernel does."""
        first = first_start.SETTINGS_FILE not in self.card
        user_data = self.card.get(first_start.USER_DATA_FILE, b"")
        super().restart()
        if not first or self.admin_password is not None:
            return
        found = re.search(rb'^  passwd: "([^"]+)"$', user_data, re.MULTILINE)
        if found and found.group(1).decode("ascii") == LINE and self.takes_password:
            self.admin_password = self.given
            self.log += first_start_password.FIRST_START_LINE + "\n"
        else:
            self.log += NOT_TAKEN_LINE + "\n"

    def timed_own_sign_ins(self):
        """What signing in with the Pi's own password measured."""
        self.trip(OWN_SIGN_INS_EVENT)
        return OWN_MEASURED

    def remove_password(self, password):
        """Removes the admin's password file."""
        self.trip(REMOVE_PASSWORD_EVENT)
        self.admin_password = None

    def claimed(self):
        """Whether the admin has a password."""
        self.trip(CLAIMED_EVENT)
        return self.admin_password is not None

    def shows_claim_code(self):
        """Whether the screen shows a claim code, which it does while the admin has no password."""
        self.trip(CLAIM_CODE_EVENT)
        return self.admin_password is None

    def memory(self):
        """The board's memory."""
        self.trip(MEMORY_EVENT)
        return MEMORY

    def timed_sign_ins(self, password):
        """What signing in with PASSWORD measured, or the admin's refusal of it."""
        self.trip(SIGN_INS_EVENT)
        if password != self.admin_password and not self.takes_any:
            raise refused(testloop.REASON_PASSWORD_REFUSED)
        return MEASURED

    def refuses(self, password):
        """Whether the admin refuses PASSWORD."""
        self.trip(REFUSES_EVENT)
        return password != self.admin_password and not self.takes_any

    def own_password_back(self, password):
        """Gives the admin the Pi's own password again; BACKS keeps the password the check said it may have."""
        self.trip(PASSWORD_BACK_EVENT)
        self.backs.append(password)
        self.admin_password = OWN_PASSWORD


class CheckTestCase(unittest.TestCase):
    """A test of the check's sequence on a FakePasswordPi: PI, and NOTES, the lines the check says."""

    def setUp(self):
        self.pi = FakePasswordPi()
        self.notes = []

    def execute(self):
        """What first_start_password.run() returns for the test's Pi."""
        return first_start_password.run(self.pi, checks.setting_value, self.notes.append)

    def failure(self, kind=first_start.FirstStartFailed):
        """The message of the KIND the check raises for the test's Pi."""
        with self.assertRaises(kind) as raised:
            self.execute()
        return str(raised.exception)

    def put_back(self):
        """Asserts that the Pi has its own password and files again, answers to its own name and was started again."""
        self.assertEqual(self.pi.admin_password, OWN_PASSWORD)
        self.assertEqual(self.pi.card, ORIGINAL_FILES)
        self.assertEqual(self.pi.answers_as, OWN_NAME)
        self.assertEqual(self.pi.events[-2:], [first_start_test.OWN_NAME_EVENT, first_start_test.OWN_SIGN_IN_EVENT])

    def no_secret_in(self, *texts):
        """Asserts that none of TEXTS and no note holds the password, its line, or a word of the card's files."""
        for text in texts + tuple(self.notes):
            for word in (PASSWORD, LINE, OWN_PASSWORD) + SECRET_WORDS:
                self.assertNotIn(word, text)


class SuccessTest(CheckTestCase):
    def test_a_pi_that_takes_the_password_passes_and_gets_its_password_and_files_back(self):
        result = self.execute()
        self.assertIn('"%s"' % first_start_password.FIRST_START_LINE, result)
        self.assertIn("with the yescrypt line of Raspberry Pi Imager: %s;" % MEASURED, result)
        self.assertIn("with the Pi's own scrypt line before: %s;" % OWN_MEASURED, result)
        self.assertIn('memory {"available_mb": 3300, "total_mb": 3791}', result)
        self.put_back()
        self.assertEqual(self.pi.boots, 2)
        self.no_secret_in(result)

    def test_the_card_names_the_pis_own_name_and_a_user_with_the_line_when_the_pi_starts(self):
        self.execute()
        first = self.pi.at_restart[0]
        self.assertEqual(first[first_start.USER_DATA_FILE], CHECK_USER_DATA)
        self.assertNotIn(first_start.SETTINGS_FILE, first)
        self.assertNotIn(first_start.NETWORK_CONFIG_FILE, first)
        self.assertNotIn(b"hostname=", first[first_start.CMDLINE_FILE])

    def test_the_own_sign_ins_are_timed_before_anything_changes_and_the_password_goes_last(self):
        self.execute()
        events = self.pi.events
        timed = events.index(OWN_SIGN_INS_EVENT)
        self.assertTrue(all(event.startswith("read ") for event in events[:timed]), events[:timed])
        restart = events.index(first_start_test.RESTART_EVENT)
        self.assertEqual(events[restart - 2:restart],
                         [first_start_test.REMOVE_EVENT % first_start.SETTINGS_FILE, REMOVE_PASSWORD_EVENT])

    def test_the_password_goes_back_before_the_files_and_names_the_password_the_admin_may_have(self):
        self.execute()
        events = self.pi.events
        back = events.index(PASSWORD_BACK_EVENT)
        self.assertGreater(back, events.index(REFUSES_EVENT))
        self.assertLess(back, events.index(first_start_test.WRITE_EVENT % first_start.SETTINGS_FILE, back))
        self.assertEqual(self.pi.backs, [PASSWORD])

    def test_the_right_password_signs_in_before_the_wrong_one_is_tried(self):
        self.execute()
        self.assertLess(self.pi.events.index(SIGN_INS_EVENT), self.pi.events.index(REFUSES_EVENT))


class FirstStartTest(CheckTestCase):
    def test_a_kernel_that_takes_no_password_fails_without_a_sign_in_and_quotes_its_line(self):
        self.pi.takes_password = False
        message = self.failure()
        self.assertIn("the admin has no password after the first start", message)
        self.assertIn("the screen shows a claim code", message)
        self.assertIn("it has: %s" % NOT_TAKEN_LINE, message)
        self.assertNotIn(SIGN_INS_EVENT, self.pi.events)
        self.assertNotIn(REFUSES_EVENT, self.pi.events)
        self.put_back()
        self.no_secret_in(message)

    def test_a_kernel_that_refuses_the_password_of_the_line_fails(self):
        self.pi.given = OTHER_PASSWORD
        message = self.failure()
        self.assertIn("the admin does not sign in with the password of the line in user-data", message)
        self.assertNotIn(REFUSES_EVENT, self.pi.events)
        self.put_back()
        self.no_secret_in(message)

    def test_a_kernel_that_signs_in_with_any_password_fails(self):
        self.pi.takes_any = True
        message = self.failure()
        self.assertEqual(message, "the admin signs in with a password that is not the one of the line in user-data")
        self.put_back()

    def test_a_log_without_the_line_fails_although_the_password_signs_in(self):
        self.pi.fail(first_start_test.LOG_EVENT, testloop.NoAnswer("GET /api/test/log: no answer"))
        message = self.failure()
        self.assertEqual(message, "GET /api/test/log: no answer")
        self.assertIn(SIGN_INS_EVENT, self.pi.events)
        self.put_back()


class FailureTest(CheckTestCase):
    def test_a_write_that_fails_leaves_the_password_alone_and_puts_the_files_back(self):
        self.pi.fail(first_start_test.WRITE_EVENT % first_start.USER_DATA_FILE, testloop.NoAnswer("no answer"))
        with self.assertRaises(testloop.NoAnswer):
            self.execute()
        self.assertNotIn(REMOVE_PASSWORD_EVENT, self.pi.events)
        self.assertNotIn(PASSWORD_BACK_EVENT, self.pi.events)
        self.put_back()

    def test_own_sign_ins_that_fail_change_nothing(self):
        self.pi.fail(OWN_SIGN_INS_EVENT, checks.CheckFailed("next4 answered no ping"))
        with self.assertRaises(checks.CheckFailed):
            self.execute()
        self.assertEqual(self.pi.boots, 0)
        self.assertEqual(self.pi.card, ORIGINAL_FILES)
        self.assertFalse(any(event.startswith(("write ", "remove ")) for event in self.pi.events), self.pi.events)

    def test_a_removal_without_an_answer_still_gives_the_password_back(self):
        self.pi.fail(REMOVE_PASSWORD_EVENT, testloop.NoAnswer("no answer"))
        with self.assertRaises(testloop.NoAnswer):
            self.execute()
        self.assertEqual(self.pi.backs, [PASSWORD])
        self.put_back()

    def test_a_start_that_fails_gives_the_password_and_the_files_back(self):
        self.pi.fail(first_start_test.RESTART_EVENT, checks.CheckFailed("NeXTSTEP did not shut down"))
        message = self.failure(checks.CheckFailed)
        self.assertEqual(message, "NeXTSTEP did not shut down")
        self.assertEqual(self.pi.backs, [PASSWORD])
        self.put_back()

    def test_a_keyboard_interrupt_gives_the_password_and_the_files_back(self):
        self.pi.fail(first_start_test.RESTART_EVENT, KeyboardInterrupt())
        with self.assertRaises(KeyboardInterrupt):
            self.execute()
        self.put_back()

    def test_a_password_that_cannot_be_given_back_is_named_with_what_failed_before_and_the_files_still_go_back(self):
        self.pi.takes_password = False
        self.pi.fail(PASSWORD_BACK_EVENT, refused(testloop.REASON_TOO_MANY_ATTEMPTS, http.HTTPStatus.TOO_MANY_REQUESTS))
        message = self.failure()
        self.assertTrue(message.startswith("the Pi was not put back as it was: the Pi's own admin password could not "
                                           "be given back: "), message)
        self.assertIn(testloop.REASON_TOO_MANY_ATTEMPTS, message)
        self.assertIn("; before that: the admin has no password after the first start", message)
        self.assertEqual(self.pi.card, ORIGINAL_FILES)
        self.no_secret_in(message)

    def test_a_pi_that_is_not_found_is_named_and_the_restore_of_the_files_says_so_too(self):
        self.pi.fail(first_start_test.LOCATE_EVENT, first_start.FirstStartFailed("the Pi answered nowhere"), times=None)
        message = self.failure()
        self.assertIn("the Pi's own admin password could not be given back: the Pi answered nowhere", message)
        self.assertIn("the Pi was not reached: the Pi answered nowhere", message)
        self.assertNotIn(PASSWORD_BACK_EVENT, self.pi.events)

    def test_a_card_that_cannot_be_read_is_refused_before_anything_changes(self):
        self.pi.release_build = True
        message = self.failure()
        self.assertIn("nothing on the card changed", message)
        self.assertNotIn(OWN_SIGN_INS_EVENT, self.pi.events)
        self.assertEqual(self.pi.boots, 0)


class LineTest(unittest.TestCase):
    """The password and its line come from the host test that checks one against the other, and the user's lines are
    Raspberry Pi Imager's."""

    def test_the_password_and_the_line_are_the_host_tests(self):
        with open(os.path.join(testloop.ROOT, first_start_password.LINE_SOURCE), encoding="utf-8") as source:
            text = source.read()
        self.assertIn('%s = "%s";' % (first_start_password.LINE_CONSTANT, LINE), text)
        self.assertIn('%s = "%s";' % (first_start_password.PASSWORD_CONSTANT, PASSWORD), text)
        self.assertTrue(LINE.startswith("$y$jB5$"), "the line is no yescrypt line of the Imager's cost")
        self.assertNotEqual(first_start_password.WRONG_PASSWORD, PASSWORD)

    def test_a_host_test_without_the_constants_is_refused(self):
        with tempfile.TemporaryDirectory(prefix="first-start-password-test-") as root:
            path = os.path.join(root, first_start_password.LINE_SOURCE)
            os.makedirs(os.path.dirname(path))
            with open(path, "w", encoding="utf-8") as source:
                source.write('constexpr std::string_view kGoodPassword = "a password";\n')
            with self.assertRaises(first_start.FirstStartFailed) as raised:
                first_start_password.imager_password(root)
        self.assertIn(first_start_password.LINE_CONSTANT, str(raised.exception))

    def test_the_users_lines_are_the_imagers_with_the_line_quoted(self):
        self.assertEqual(first_start_password.user_lines("$y$jB5$salt$hash"),
                         ("user:", '  name: "imager"', "  shell: /bin/bash", "  lock_passwd: false",
                          '  passwd: "$y$jB5$salt$hash"'))

    def test_only_the_first_starts_lines_about_the_password_are_quoted(self):
        log = "\n".join(["prvsly: Previously 0.3.0", "admin: First start: the Pi is called next4",
                         "admin: " + NOT_TAKEN_LINE, "admin: the password was changed"]
                        + ["admin: First start: a password %d" % number for number in range(5)])
        quoted = first_start_password.password_lines(log)
        self.assertEqual(quoted, ["admin: " + NOT_TAKEN_LINE, "admin: First start: a password 0",
                                  "admin: First start: a password 1"])


class SourceTest(unittest.TestCase):
    """What the check names of the kernel is the kernel's."""

    def text_of(self, relative):
        """The text of the file RELATIVE to the repository's root."""
        with open(os.path.join(testloop.ROOT, relative), encoding="utf-8") as source:
            return source.read()

    def test_the_line_of_the_first_start_is_the_kernels(self):
        text = self.text_of("boards/raspberry-pi/admin/first_start_card.cpp")
        prefix, _, rest = first_start_password.FIRST_START_LINE.partition("yescrypt")
        self.assertIn('"%s"' % prefix, text)
        self.assertIn('"yescrypt"', text)
        self.assertIn('"%s"' % rest, text)
        self.assertIn(first_start_password.FIRST_START_MARK, prefix)
        self.assertIn(first_start_password.PASSWORD_WORD, prefix)

    def test_the_line_of_a_password_that_is_not_taken_is_the_kernels(self):
        text = self.text_of("boards/raspberry-pi/admin/first_start_card.cpp")
        for part in ('"First start: the password in "', '" is no hash the admin checks"',
                     '", the admin shows its claim code"'):
            self.assertIn(part, text)

    def test_the_routes_and_the_member_are_the_kernels(self):
        self.assertIn('"%s"' % testloop.REMOVE_PASSWORD_ROUTE, self.text_of("interface/admin-test/test_routes.cpp"))
        self.assertIn('"%s"' % first_start_password.MEMORY_MEMBER,
                      self.text_of("interface/admin-board/shared_members.cpp"))


class TestLoopStandIns(unittest.TestCase):
    """A test whose testloop requests are played by stand-ins, with testloop's tables emptied before and after."""

    def setUp(self):
        for table in (testloop.ALIASES, testloop.FIXED_ADDRESSES, testloop.SESSIONS, testloop.ANSWERING,
                      testloop.PASSWORDS):
            table.clear()
            self.addCleanup(table.clear)

    def patch(self, module, name, *arguments, **named):
        """Gives MODULE's NAME a stand-in for the rest of the test and returns it."""
        patched = unittest.mock.patch.object(module, name, *arguments, **named)
        stand_in = patched.start()
        self.addCleanup(patched.stop)
        return stand_in


class PasswordPiTest(TestLoopStandIns):
    """PasswordPi's requests and tables, with testloop's requests played by stand-ins."""

    def setUp(self):
        super().setUp()
        self.backs = []
        self.timed = []
        self.pi = first_start_password.PasswordPi(
            OWN_HOST, lambda host: None, lambda host, others: self.backs.append((host, others)),
            lambda host, password: self.timed.append((host, password)) or MEASURED)

    def test_the_removal_is_sent_once_to_the_route_and_later_sign_ins_use_the_new_password(self):
        request = self.patch(testloop, "request", return_value=b'{"ok":true}')
        self.pi.remove_password(PASSWORD)
        request.assert_called_once_with(ADDRESS_LABEL, testloop.REMOVE_PASSWORD_ROUTE, b"", "POST")
        self.assertEqual(testloop.PASSWORDS, {OWN_HOST: PASSWORD})

    def test_a_removal_the_admin_does_not_confirm_fails_and_the_new_password_is_still_named(self):
        self.patch(testloop, "request", return_value=b'{"ok":false}')
        with self.assertRaises(first_start.FirstStartFailed) as raised:
            self.pi.remove_password(PASSWORD)
        self.assertNotIn(PASSWORD, str(raised.exception))
        self.assertEqual(testloop.PASSWORDS, {OWN_HOST: PASSWORD})

    def test_leaving_the_block_forgets_the_password_the_requests_sign_in_with(self):
        self.patch(testloop, "answering_address", return_value=KEPT_ADDRESS)
        with self.pi:
            testloop.PASSWORDS[OWN_HOST] = PASSWORD
        self.assertEqual((testloop.PASSWORDS, testloop.ALIASES, testloop.FIXED_ADDRESSES), ({}, {}, {}))

    def test_a_claim_code_shows_unless_the_route_says_none_does(self):
        exchange = self.patch(testloop, "exchange", return_value=(b'{"code":"12345678"}', {}))
        self.assertTrue(self.pi.shows_claim_code())
        exchange.assert_called_once_with(ADDRESS_LABEL, testloop.CLAIM_CODE_ROUTE)
        exchange.side_effect = testloop.Refused("GET", testloop.CLAIM_CODE_ROUTE, http.HTTPStatus.NOT_FOUND,
                                                REFUSED_BODY % testloop.REASON_NO_CLAIM_CODE)
        self.assertFalse(self.pi.shows_claim_code())
        exchange.side_effect = testloop.Refused("GET", testloop.CLAIM_CODE_ROUTE, http.HTTPStatus.NOT_FOUND,
                                                REFUSED_BODY % "request.not-found")
        with self.assertRaises(testloop.Refused):
            self.pi.shows_claim_code()

    def test_the_admin_is_asked_at_the_host_the_requests_go_to(self):
        claimed = self.patch(testloop, "claimed", return_value=True)
        refuses = self.patch(testloop, "password_refused", return_value=True)
        self.patch(testloop, "exchange", return_value=(b'{"model":"Raspberry Pi 4 Model B","memory":{"total_mb":3791}}', {}))
        self.patch(testloop, "admin_password", return_value=OWN_PASSWORD)
        self.assertTrue(self.pi.claimed())
        self.assertTrue(self.pi.refuses(OTHER_PASSWORD))
        self.assertEqual(self.pi.memory(), {"total_mb": 3791})
        self.assertEqual(self.pi.timed_sign_ins(PASSWORD), MEASURED)
        self.assertEqual(self.pi.timed_own_sign_ins(), MEASURED)
        self.pi.own_password_back(PASSWORD)
        claimed.assert_called_once_with(ADDRESS_LABEL)
        refuses.assert_called_once_with(ADDRESS_LABEL, OTHER_PASSWORD)
        self.assertEqual(self.timed, [(ADDRESS_LABEL, PASSWORD), (ADDRESS_LABEL, OWN_PASSWORD)])
        self.assertEqual(self.backs, [(ADDRESS_LABEL, (PASSWORD,))])


class StandInAdmin:
    """An admin for the tests of the password's way back: its PASSWORD, None for none, the SESSIONS it holds, the
    sign-ins it refuses as a lockout before it answers (LOCKED), and CALLS, what it was asked, as tuples."""

    def __init__(self, password, sessions=()):
        self.password = password
        self.sessions = set(sessions)
        self.locked = 0
        self.calls = []

    def lockout(self):
        """Raises the admin's refusal of a locked out source while LOCKED lasts, and counts it down."""
        if self.locked:
            self.locked -= 1
            raise refused(testloop.REASON_TOO_MANY_ATTEMPTS, http.HTTPStatus.TOO_MANY_REQUESTS)

    def sign_in(self, host, password):
        """Signs in with PASSWORD, as testloop.sign_in()."""
        self.calls.append(("sign in", password))
        self.lockout()
        if password != self.password:
            raise refused(testloop.REASON_PASSWORD_REFUSED)
        self.sessions.add("prvsly_session=%s" % password)
        return "prvsly_session=%s" % password

    def claim(self, host):
        """Claims the admin with OWN_PASSWORD, as testloop.claim()."""
        self.calls.append(("claim",))
        self.lockout()
        self.password = OWN_PASSWORD
        testloop.SESSIONS[host] = COOKIE
        return True

    def choose(self, host, cookie, password):
        """Chooses PASSWORD with the session COOKIE, as testloop.choose_password()."""
        self.calls.append(("choose", cookie, password))
        if cookie not in self.sessions:
            raise refused(testloop.REASON_PASSWORD_REQUIRED)
        self.password = password
        self.sessions = {NEW_COOKIE}
        return NEW_COOKIE


class PasswordBackTest(TestLoopStandIns):
    """checks.own_password_back() gives the Pi's own password back with the session it holds, by a claim or by a
    sign-in, and waits past a lockout."""

    def admin(self, password, sessions=()):
        """A StandInAdmin with PASSWORD and SESSIONS that plays testloop's requests for the rest of the test."""
        admin = StandInAdmin(password, sessions)
        self.patch(testloop, "sign_in", admin.sign_in)
        self.patch(testloop, "claim", admin.claim)
        self.patch(testloop, "choose_password", admin.choose)
        self.patch(testloop, "claimed", lambda host: admin.password is not None)
        self.patch(testloop, "signed_in", lambda host, cookie: cookie in admin.sessions)
        self.patch(testloop, "admin_password", lambda: OWN_PASSWORD)
        self.patch(checks, "lease_kept", lambda host, who: contextlib.nullcontext())
        self.patch(checks, "LOCKOUT_POLL_SECONDS", 0)
        testloop.ALIASES[ADDRESS_LABEL] = OWN_HOST
        testloop.PASSWORDS[OWN_HOST] = PASSWORD
        return admin

    def back(self):
        """Gives the password back at the address the check reaches the Pi at."""
        checks.own_password_back(ADDRESS_LABEL, SESSION, (PASSWORD,))

    def test_a_session_the_admin_still_holds_chooses_the_password_without_a_sign_in(self):
        admin = self.admin(OTHER_PASSWORD, {COOKIE})
        testloop.SESSIONS[ADDRESS_LABEL] = COOKIE
        self.back()
        self.assertEqual(admin.calls, [("choose", COOKIE, OWN_PASSWORD)])
        self.assertEqual(admin.password, OWN_PASSWORD)
        self.assertEqual(testloop.SESSIONS[ADDRESS_LABEL], NEW_COOKIE)
        self.assertEqual(testloop.PASSWORDS, {})

    def test_a_pi_without_a_password_is_claimed_also_where_it_holds_the_session(self):
        admin = self.admin(None, {COOKIE})
        testloop.SESSIONS[ADDRESS_LABEL] = COOKIE
        self.back()
        self.assertEqual(admin.calls, [("claim",)])
        self.assertEqual(admin.password, OWN_PASSWORD)
        self.assertEqual(testloop.PASSWORDS, {})

    def test_a_claim_waits_past_a_lockout(self):
        admin = self.admin(None)
        admin.locked = 3
        self.back()
        self.assertEqual(admin.calls, [("claim",)] * 4)
        self.assertEqual(admin.password, OWN_PASSWORD)

    def test_without_a_session_the_password_the_first_start_gave_signs_in_and_the_own_one_is_chosen(self):
        admin = self.admin(PASSWORD)
        testloop.SESSIONS[ADDRESS_LABEL] = COOKIE
        self.back()
        self.assertEqual(admin.calls, [("sign in", OWN_PASSWORD), ("sign in", PASSWORD),
                                       ("choose", "prvsly_session=%s" % PASSWORD, OWN_PASSWORD),
                                       ("sign in", OWN_PASSWORD)])
        self.assertEqual(testloop.SESSIONS[ADDRESS_LABEL], "prvsly_session=%s" % OWN_PASSWORD)
        self.assertEqual(testloop.PASSWORDS, {})

    def test_a_pi_that_has_its_own_password_already_is_only_signed_in_to(self):
        admin = self.admin(OWN_PASSWORD)
        self.back()
        self.assertEqual(admin.calls, [("sign in", OWN_PASSWORD)] * 2)

    def test_a_pi_with_a_password_nobody_named_fails_after_one_try_of_each(self):
        admin = self.admin(OTHER_PASSWORD)
        with self.assertRaises(checks.CheckFailed) as raised:
            self.back()
        self.assertEqual(admin.calls, [("sign in", OWN_PASSWORD), ("sign in", PASSWORD)])
        for password in (PASSWORD, OWN_PASSWORD, OTHER_PASSWORD):
            self.assertNotIn(password, str(raised.exception))

    def test_a_lockout_past_its_deadline_is_raised_by_the_wait(self):
        calls = []

        def locked():
            calls.append("asked")
            raise refused(testloop.REASON_TOO_MANY_ATTEMPTS, http.HTTPStatus.TOO_MANY_REQUESTS)

        self.patch(checks, "LOCKOUT_POLL_SECONDS", 0)
        with self.assertRaises(testloop.Refused) as raised:
            checks.past_lockout(locked, 0)
        self.assertEqual(raised.exception.reason, testloop.REASON_TOO_MANY_ATTEMPTS)
        self.assertEqual(calls, ["asked"])

    def test_the_wait_passes_any_other_refusal_on_at_once(self):
        def refusing():
            raise refused(testloop.REASON_PASSWORD_REFUSED)

        with self.assertRaises(testloop.Refused) as raised:
            checks.past_lockout(refusing, checks.lockout_deadline())
        self.assertEqual(raised.exception.reason, testloop.REASON_PASSWORD_REFUSED)


class FakePinger:
    """A stand-in for checks.Pinger: a context manager whose wait_for() gives REPLIES once its condition holds."""

    def __init__(self, hostname):
        self.hostname = hostname
        self.replies = []
        FakePinger.made.append(self)

    def __enter__(self):
        return self

    def __exit__(self, *exception):
        self.ended = True

    def wait_for(self, condition, missing):
        """REPLIES, with one more that came after every sign-in so far."""
        self.replies.append(checks.PingReply(FakePinger.clock() + 1, len(self.replies), 2.0))
        if not condition(self.replies):
            raise checks.CheckFailed(missing)
        return list(self.replies)


class TimedSignInsTest(TestLoopStandIns):
    """checks.timed_sign_ins() signs in a few times while the Pi is pinged, ends each session, and says what it
    measured."""

    def setUp(self):
        super().setUp()
        self.now = 1000.0
        self.calls = []
        FakePinger.made = []
        FakePinger.clock = lambda: self.now
        self.patch(checks, "Pinger", FakePinger)
        self.patch(testloop, "answering_address", return_value=KEPT_ADDRESS)
        self.patch(checks.time, "monotonic", lambda: self.now)
        self.patch(checks.time, "time", lambda: self.now)
        self.patch(testloop, "sign_out", lambda host, cookie: self.calls.append(("out", host, cookie)))

    def sign_in(self, host, password):
        """Signs in, which takes a fifth of a second longer each time."""
        self.calls.append(("in", host, password))
        self.now += 0.2 * len([call for call in self.calls if call[0] == "in"])
        return "cookie %d" % len(self.calls)

    def test_each_sign_in_is_timed_and_its_session_ended_and_the_pi_pinged_at_its_address(self):
        self.patch(testloop, "sign_in", self.sign_in)
        text = checks.timed_sign_ins(ADDRESS_LABEL, PASSWORD)
        self.assertEqual([call[0] for call in self.calls], ["in", "out"] * checks.SIGN_INS_TIMED)
        self.assertEqual({call[1:] for call in self.calls if call[0] == "in"}, {(ADDRESS_LABEL, PASSWORD)})
        self.assertEqual(FakePinger.made[0].hostname, KEPT_ADDRESS[0])
        self.assertTrue(FakePinger.made[0].ended)
        self.assertTrue(text.startswith("5 sign-ins took 600 ms at the median, 200 to 1000 ms; over them the longest "
                                        "gap between two ping replies was "), text)
        self.assertTrue(text.endswith("and 0 pings were lost"), text)
        self.assertNotIn(PASSWORD, text)

    def test_a_refused_password_is_raised_and_the_pinger_ended(self):
        self.patch(testloop, "sign_in", side_effect=refused(testloop.REASON_PASSWORD_REFUSED))
        with self.assertRaises(testloop.Refused):
            checks.timed_sign_ins(ADDRESS_LABEL, PASSWORD)
        self.assertTrue(FakePinger.made[0].ended)

    def test_the_text_gives_the_median_the_range_the_gap_the_round_trip_and_the_lost_pings(self):
        text = checks.sign_ins_text([0.21, 0.19, 0.4], checks.HoldPings(23.4, 8.6, 1))
        self.assertEqual(text, "3 sign-ins took 210 ms at the median, 190 to 400 ms; over them the longest gap between "
                               "two ping replies was 23 ms, the longest round trip 9 ms, and 1 pings were lost")
        self.assertIn("the longest round trip no reply,", checks.sign_ins_text([0.2], checks.HoldPings(200.0, None, 0)))


class RegistrationTest(unittest.TestCase):
    """The check is a check of checks.py that runs only where it is named."""

    NAME = "imager-password"

    def test_the_check_is_known_by_its_name_and_takes_the_session(self):
        self.assertIs(checks.SESSION_CHECKS[self.NAME], checks.check_imager_password)
        self.assertIn(self.NAME, checks.ALL_CHECKS)
        self.assertEqual(list(checks.chosen_checks([self.NAME])), [self.NAME])

    def test_the_check_runs_only_where_it_is_named(self):
        self.assertNotIn(self.NAME, checks.DEFAULT_CHECKS)
        self.assertNotIn(self.NAME, checks.CHECKS)

    def test_the_check_is_described_in_the_head_of_checks_py(self):
        self.assertEqual(checks.__doc__.count(self.NAME), 3)
        self.assertGreater(checks.__doc__.count("    " + self.NAME), 0)

    def test_the_check_runs_with_the_restart_the_way_back_and_the_timing_of_checks_py(self):
        with unittest.mock.patch.object(testloop, "status", return_value={"commit": "abc"}), \
                unittest.mock.patch.object(first_start_password, "check", return_value="the line") as run, \
                unittest.mock.patch.object(checks, "restart_pi") as restart, \
                unittest.mock.patch.object(checks, "own_password_back") as back:
            self.assertEqual(checks.check_imager_password(OWN_HOST, SESSION), "the line")
            host, restart_pi, read_setting, note, password_back, timed = run.call_args.args
            self.assertEqual(host, OWN_HOST)
            self.assertIs(read_setting, checks.setting_value)
            self.assertIs(note, checks.note)
            self.assertIs(timed, checks.timed_sign_ins)
            restart_pi(ADDRESS_LABEL)
            password_back(ADDRESS_LABEL, (PASSWORD,))
        restart.assert_called_once_with(ADDRESS_LABEL, SESSION, "abc", False)
        back.assert_called_once_with(ADDRESS_LABEL, SESSION, (PASSWORD,))


if __name__ == "__main__":
    unittest.main()

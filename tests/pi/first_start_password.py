"""The imager-password check of tests/pi/checks.py: a Pi that starts for the first time takes the password of the user
that Raspberry Pi Imager wrote into `user-data` on its card as its admin password.

A start where the card holds no `previously.cfg` is a first start. Where the card holds no `previously.password` then,
the kernel keeps the `passwd` line of the user in `user-data`, a yescrypt hash, as the admin's password file and logs
FIRST_START_LINE before the admin starts (PrepareFirstStartPassword() in boards/raspberry-pi/admin/first_start_card.cpp).
The admin then asks for that password from its first request and shows no claim code. The check proves that on a test
Pi with nobody at it, on the frame of the imager-hostname check (tests/pi/first_start.py):

1. It reads the four files of the card's first start and keeps each (first_start.read_card()), and signs in with the
   Pi's own password a few times, timed, which is checked against an scrypt line.
2. It changes the card as the imager-hostname check does (first_start.planned_changes()), with a `user-data` that names
   the Pi's own hostname, so the Pi keeps its name, and a user whose `passwd` is the yescrypt line of the password the
   host tests check it against (imager_password()). Last it removes the admin's password file (PasswordPi.remove_password()).
3. It starts the Pi again and verifies (verify()): the admin has a password, the screen shows no claim code, the log
   since the start holds FIRST_START_LINE, the password of the line signs in, timed, and another one is refused.
4. It gives the Pi its own admin password back and puts the four files back (first_start.restore()) after every failure
   from step 2 on, a KeyboardInterrupt included, then the Pi's own name has to answer and take the Pi's own password.

No line, no failure and no file shows a password, a hash or what a file of the card holds.
"""

import json
import os

import first_start
import testloop

# The host test whose constants name the password and the yescrypt line Raspberry Pi Imager's own code made for it,
# relative to the repository's root, and the names of the two constants. The test proves that the kernel's check takes
# the password for the line, so the check on the Pi reads both from it.
LINE_SOURCE = os.path.join("interface", "admin-crypto", "yescrypt_test.cpp")
LINE_CONSTANT = "kGoodLine"
PASSWORD_CONSTANT = "kGoodPassword"
# A password the line is not the hash of, which the admin has to refuse.
WRONG_PASSWORD = "not the password of the line"
# The lines of the user Raspberry Pi Imager v2.1.0 writes into `user-data` after the hostname's, the last with the
# password's line (generateCloudInitUserData() in its src/customization_generator.cpp), and the name the check gives
# the user, which the kernel does not read.
USER_LINES = ("user:", '  name: "%s"', "  shell: /bin/bash", "  lock_passwd: false")
USER_PASSWORD_LINE_FORMAT = '  passwd: "%s"'
USER_NAME = "imager"
# The kernel's line for a first start that took the Imager's yescrypt line (PrepareFirstStartPassword() and HashName()
# in boards/raspberry-pi/admin/first_start_card.cpp), and the words every line of the first start about the password
# holds, which a failure quotes. None of them holds the line.
FIRST_START_LINE = "First start: the admin takes the password set in Raspberry Pi Imager, a yescrypt hash"
FIRST_START_MARK = "First start:"
PASSWORD_WORD = "password"
# How many of the kernel's lines a failure quotes at most: `3`.
LINES_QUOTED = 3
# The member of GET first_start.PI_ROUTE's answer that holds the board's memory in MB, total and available (kKeyMemory in
# interface/admin-board/shared_members.cpp).
MEMORY_MEMBER = "memory"


def imager_password(root=testloop.ROOT):
    """The password the check's `user-data` names and its yescrypt line, as (password, line), read from the host test
    that checks one against the other (LINE_SOURCE under ROOT, the repository's root by default). Raises
    first_start.FirstStartFailed where the test defines one of them no longer, before the Pi is touched."""
    found = [testloop.source_string(LINE_SOURCE, name, root) for name in (PASSWORD_CONSTANT, LINE_CONSTANT)]
    if None in found:
        raise first_start.FirstStartFailed("%s defines no %s or no %s, so the check has no password whose line the "
                                           "host tests prove" % (LINE_SOURCE, PASSWORD_CONSTANT, LINE_CONSTANT))
    return tuple(found)


def user_lines(line):
    """The lines of `user-data` that name a user whose password's hash is LINE, as Raspberry Pi Imager writes them."""
    return tuple(text % USER_NAME if "%s" in text else text for text in USER_LINES) + (USER_PASSWORD_LINE_FORMAT % line,)


def password_lines(log):
    """The lines of LOG that the first start wrote about the admin's password (FIRST_START_MARK, PASSWORD_WORD), at most
    LINES_QUOTED, as a failure quotes them."""
    return [line.strip() for line in log.splitlines()
            if FIRST_START_MARK in line and PASSWORD_WORD in line][:LINES_QUOTED]


class PasswordPi(first_start.CardPi):
    """The Pi the check acts on: a first_start.CardPi that also removes the admin's password file, asks the admin
    whether it has a password and shows a claim code, signs in with a password, timed, and gives the Pi its own
    password back.

    PASSWORD_BACK is a function of a host and of the passwords the admin may have besides the Pi's own, which gives the
    admin on that host the Pi's own password whatever it has by then (checks.own_password_back()). TIMED_SIGN_INS is a
    function of a host and a password that signs in to it with that password several times and returns what it
    measured, as a clause of the check's line (checks.timed_sign_ins())."""

    def __init__(self, own_host, restart_pi, password_back, timed_sign_ins):
        """The Pi named OWN_HOST, which is not reached yet (first_start.CardPi)."""
        super().__init__(own_host, restart_pi)
        self.password_back = password_back
        self.timed = timed_sign_ins

    def __exit__(self, *exception):
        """Forgets what first_start.CardPi keeps, and the password the requests sign in again with."""
        testloop.PASSWORDS.pop(self.own_host, None)
        super().__exit__(*exception)

    def remove_password(self, password):
        """Removes the admin's password file (testloop.REMOVE_PASSWORD_ROUTE), sent once, after which the Pi has no
        password until it starts. A request that has to sign in again from then on does so with PASSWORD, the one the
        first start gives the admin (testloop.PASSWORDS)."""
        testloop.PASSWORDS[self.own_host] = password
        self.require_ok("the admin's password", testloop.request(self.current, testloop.REMOVE_PASSWORD_ROUTE, b"", "POST"))

    def claimed(self):
        """Whether the admin has a password (testloop.claimed())."""
        return testloop.claimed(self.current)

    def shows_claim_code(self):
        """Whether the Pi's screen shows a claim code, as the test build answers it without a session
        (testloop.CLAIM_CODE_ROUTE): False where it gives testloop.REASON_NO_CLAIM_CODE. Raises testloop.Refused for any
        other refusal."""
        try:
            testloop.exchange(self.current, testloop.CLAIM_CODE_ROUTE)
        except testloop.Refused as refused:
            if refused.reason != testloop.REASON_NO_CLAIM_CODE:
                raise
            return False
        return True

    def timed_sign_ins(self, password):
        """What signing in with PASSWORD several times measured, as a clause (TIMED_SIGN_INS). Raises testloop.Refused
        where the admin refuses PASSWORD."""
        return self.timed(self.current, password)

    def timed_own_sign_ins(self):
        """What signing in with the Pi's own password several times measured (timed_sign_ins())."""
        return self.timed_sign_ins(testloop.admin_password())

    def refuses(self, password):
        """Whether the admin refuses to sign in with PASSWORD (testloop.password_refused()), which it counts as a wrong
        password from this Mac."""
        return testloop.password_refused(self.current, password)

    def memory(self):
        """The board's memory as GET first_start.PI_ROUTE answers it (MEMORY_MEMBER), None where it names none."""
        return json.loads(testloop.exchange(self.current, first_start.PI_ROUTE)[0]).get(MEMORY_MEMBER)

    def own_password_back(self, password):
        """Gives the admin the Pi's own password again, whether it has none, PASSWORD or the Pi's own by now
        (PASSWORD_BACK)."""
        self.password_back(self.current, (password,))


def verify(pi, password):
    """Whether the Pi PI, which has booted anew, took PASSWORD's line as its admin password: the admin has a password,
    the screen shows no claim code, the log since the start holds FIRST_START_LINE, PASSWORD signs in, timed, and
    WRONG_PASSWORD is refused. Every step is tried, so a failure also says what held, except the sign-ins with the two
    passwords where the admin has none, which it would count as wrong passwords from this Mac. Returns what the
    sign-ins measured and the board's memory. Raises first_start.FirstStartFailed with every step that did not hold."""
    problems = []
    measured, memory = None, None
    claimed = False
    try:
        claimed = pi.claimed()
        if not claimed:
            problems.append("the admin has no password after the first start")
        if pi.shows_claim_code():
            problems.append("the screen shows a claim code")
        memory = pi.memory()
    except testloop.TestLoopError as failure:
        problems.append(str(failure))
    try:
        log = pi.log_since_start()
        if FIRST_START_LINE not in log:
            quoted = password_lines(log)
            problems.append('the log since the start has no line "%s"%s'
                            % (FIRST_START_LINE, "; it has: %s" % " | ".join(quoted) if quoted else ""))
    except testloop.TestLoopError as failure:
        problems.append(str(failure))
    if claimed:
        try:
            measured = pi.timed_sign_ins(password)
            if not pi.refuses(WRONG_PASSWORD):
                problems.append("the admin signs in with a password that is not the one of the line in %s"
                                % first_start.USER_DATA_FILE)
        except testloop.Refused as refused:
            problems.append("the admin does not sign in with the password of the line in %s: %s"
                            % (first_start.USER_DATA_FILE, refused))
        except testloop.TestLoopError as failure:
            problems.append(str(failure))
    if problems:
        raise first_start.FirstStartFailed("; ".join(problems))
    return measured, memory


def password_back(pi, password, note):
    """Gives the Pi PI its own admin password back after a step that removed it, whether the first start gave the
    admin PASSWORD, another one or none (PasswordPi.own_password_back()), and says so through NOTE. Returns what did
    not hold, empty where the Pi's own password is back. It raises nothing for a step that fails."""
    note("the Pi's own admin password goes back")
    try:
        pi.locate()
        pi.own_password_back(password)
    except (testloop.TestLoopError, testloop.NoLease, OSError) as failure:
        return ["the Pi's own admin password could not be given back: %s" % failure]
    return []


def result_text(pi, own, measured, memory):
    """The check's line for a Pi that took the password: what held, what the sign-ins with the Imager's line measured
    and, for comparison, those with the Pi's own scrypt line (OWN, MEASURED), the board's MEMORY, which go into the
    issue, and that the Pi's own files and password are back."""
    return ('the admin of %s took the password of the user in %s at its first start: it has a password and shows no '
            'claim code, the log since the start holds "%s", another password is refused; with the yescrypt line of '
            'Raspberry Pi Imager: %s; with the Pi\'s own scrypt line before: %s; %s answered %s %s; the card\'s files '
            'and the Pi\'s own admin password are back, and %s answers and signs in again'
            % (pi.own_host, first_start.USER_DATA_FILE, FIRST_START_LINE, measured, own, first_start.PI_ROUTE,
               MEMORY_MEMBER, json.dumps(memory, sort_keys=True), pi.own_host))


def run(pi, read_setting, note):
    """The check on PI, a PasswordPi or a stand-in with its methods: reads the card, times the sign-in with the Pi's own
    password, changes the card and removes the admin's password, starts the Pi, verifies the first start (verify()),
    and gives the Pi its own password and files back (password_back(), first_start.restore()). Says each step through
    NOTE, a function of a line of text. READ_SETTING, a function of the bytes of a settings file and a key, gives the
    key's value as text, or None.

    Returns the check's line (result_text()). Raises first_start.FirstStartFailed, before anything changes, where the
    host test names no password, the card cannot be read or holds a file that could not be put back; with what verify()
    finds where the first start did not hold; and, after the restore, with every step of it that failed. The password
    and the card are put back after every failure from the first change on, a KeyboardInterrupt included."""
    password, line = imager_password()
    note("%s reads the files of its card" % pi.own_host)
    originals = first_start.read_card(pi)
    changes = first_start.planned_changes(originals, pi.own_name,
                                          read_setting(originals[first_start.SETTINGS_FILE], first_start.NETWORK_SETTING),
                                          user_lines(line))
    note("%s signs in with its own password, timed" % pi.own_host)
    own = pi.timed_own_sign_ins()
    outcome = None
    removed = False
    try:
        for file_name, content in changes:
            note("%s %s" % ("removing" if content is None else "writing", file_name))
            first_start.put_back(pi, file_name, content)
        note("removing the admin's password")
        removed = True
        pi.remove_password(password)
        note("%s starts again and takes its admin password from %s" % (pi.own_host, first_start.USER_DATA_FILE))
        pi.restart()
        outcome = verify(pi, password)
    except BaseException as failure:
        outcome = failure
        raise
    finally:
        problems = password_back(pi, password, note) if removed else []
        problems += first_start.restore(pi, originals, note)
        if problems:
            raise first_start.FirstStartFailed("the Pi was not put back as it was: %s%s" % (
                "; ".join(problems), "; before that: %s" % first_start.failure_text(outcome)
                if isinstance(outcome, BaseException) else ""))
    return result_text(pi, own, *outcome)


def check(own_host, restart_pi, read_setting, note, password_back_on, timed_sign_ins):
    """The imager-password check on the test Pi OWN_HOST: a PasswordPi (RESTART_PI says how it starts again,
    PASSWORD_BACK_ON how its admin gets the Pi's own password back, TIMED_SIGN_INS how sign-ins are measured) and run()
    on it with READ_SETTING and NOTE. Returns the check's line. Raises first_start.FirstStartFailed where the Pi's
    names cannot be built or the Pi gives no address, before it is touched, and what run() raises."""
    with PasswordPi(own_host, restart_pi, password_back_on, timed_sign_ins) as pi:
        return run(pi, read_setting, note)

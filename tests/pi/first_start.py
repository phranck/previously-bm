"""The imager-hostname check of tests/pi/checks.py: a Pi that starts for the first time takes the hostname that Raspberry
Pi Imager wrote into `user-data` on its card.

A start where the card holds no `previously.cfg` is a first start. Where neither `cmdline.txt` nor `previously.cfg`
names `hostname`, the kernel then reads the hostname line of `user-data`, saves `hostname=NAME` into `previously.cfg`
and logs FIRST_START_LINE_FORMAT before the network starts, so DHCP gives the router the new name
(PrepareFirstStartHostname() in boards/raspberry-pi/admin/first_start_card.cpp). The check proves that on a test Pi with
nobody at it, through the test build's routes for the four files in the root of the card
(FIRST_START_FILE_ROUTE, REMOVE_FIRST_START_FILE_ROUTE):

1. It reads the four files and keeps each as bytes, or as ABSENT. A Pi that cannot give them, a release build among
   them, and a card with no `previously.cfg` are left as they are (read_card()).
2. It chooses the name TEST_NAME_PREFIX and the Pi's own name make (choose_test_name()), such as `imager-next4`.
3. It changes the card in this order, so a failure early leaves a normal start (planned_changes()): `cmdline.txt` without
   `hostname=` and with the options the first start needs, `network-config` removed, `user-data` as Raspberry Pi Imager
   writes it, `previously.cfg` removed.
4. It starts the Pi again and waits until it has booted anew, then verifies (verify()): `NAME.DOMAIN` answers GET
   /api/pi with the model the Pi had, the Pi's own admin password signs in there, `previously.cfg` holds `hostname=NAME`
   and the log since the start holds FIRST_START_LINE_FORMAT.
5. It puts the four files back after every failure from step 3 on, a KeyboardInterrupt included (restore()): each file
   on its own, then a start, then the Pi's own name has to answer and take the Pi's own admin password, and each file is
   read back.

The Pi is reached through CardPi, which keeps the address the Pi has when the check begins and goes there, as the
router answers for the Pi's own name only while the Pi has it. Every request still runs under the Pi's lease
(testloop.ALIASES). A file's content is kept in memory for the length of the check and shows in no line, no failure and
no file, because the files can hold a Wi-Fi password and a password hash.
"""

import contextlib
import http
import json
import re
import time
import urllib.parse

import pilock
import testloop

# The test build's route for a file in the root of the card, with the file's name in the query NAME_QUERY: GET answers
# its bytes as text/plain, or 404 with REASON_NO_FIRST_START_FILE where the card holds none, and POST replaces it with
# its body, at most FILE_BYTES_MAX bytes (interface/admin-test/test_routes.hpp).
FIRST_START_FILE_ROUTE = "/api/test/first-start-file"
# The route that removes such a file, also where the card holds none: POST with an empty body.
REMOVE_FIRST_START_FILE_ROUTE = "/api/test/remove-first-start-file"
# The query's key, which names the file.
NAME_QUERY = "name"
# The reason GET FIRST_START_FILE_ROUTE gives where the card holds no such file.
REASON_NO_FIRST_START_FILE = "test.no-first-start-file"
# The most bytes a file may hold for the route to take it: `16384` (kFirstStartFileBytesMax in
# core/settings/first_start_files.hpp).
FILE_BYTES_MAX = 16384
# What a file reads as where the card holds none.
ABSENT = None
# The four files, by their names on the card (FirstStartFileName() in core/settings/first_start_files.hpp).
CMDLINE_FILE = "cmdline.txt"
NETWORK_CONFIG_FILE = "network-config"
USER_DATA_FILE = "user-data"
SETTINGS_FILE = "previously.cfg"
# The files in the order the check reads and changes them: the one whose removal makes the next start a first start
# comes last, so a failure early leaves a normal start.
FIRST_START_FILES = (CMDLINE_FILE, NETWORK_CONFIG_FILE, USER_DATA_FILE, SETTINGS_FILE)
# The files in the order the check puts them back: the one that makes a start a first start comes first.
RESTORE_ORDER = (SETTINGS_FILE, USER_DATA_FILE, NETWORK_CONFIG_FILE, CMDLINE_FILE)

# The admin's route of how the board is doing, which needs no session (kPathPi in interface/admin-board/pi_routes.cpp),
# and the member of its answer that names the model (kKeyModel in interface/admin-board/shared_members.cpp).
PI_ROUTE = "/api/pi"
MODEL_MEMBER = "model"
# The settings the check reads from `previously.cfg` (PRVSLY_SETTING_HOSTNAME and PRVSLY_SETTING_NETWORK in
# core/settings/settings.h): the hostname the first start saves, and the network the first start would lose with the
# file where the command line did not name it.
HOSTNAME_SETTING = "hostname"
NETWORK_SETTING = "network"

# What the test hostname begins with, and what a hostname is: 2 to 30 letters, digits and hyphens, with no hyphen at
# either end.
TEST_NAME_PREFIX = "imager-"
HOSTNAME_PATTERN = re.compile(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,28}[A-Za-z0-9])")
# The last label of a name the Pi answers itself, over mDNS: `local`. The check needs the name the router answers for.
MDNS_LABEL = "local"
# The kernel's line for a first start, with the name the Pi took (PrepareFirstStartHostname() in
# boards/raspberry-pi/admin/first_start_card.cpp), and the words the kernel's lines about the hostname hold, which a
# failure quotes.
FIRST_START_LINE_FORMAT = "First start: the Pi is called %s"
HOSTNAME_LINE_MARK = "the Pi is called"
# How many of the kernel's hostname lines a failure quotes at most: `3`.
HOSTNAME_LINES_QUOTED = 3

# The lines of the `user-data` Raspberry Pi Imager v2.0.12 writes, each ended by USER_DATA_LINE_END.
USER_DATA_HEADER = "#cloud-config"
USER_DATA_HOSTNAME_FORMAT = 'hostname: "%s"'
USER_DATA_HOSTS_LINE = "manage_etc_hosts: true"
USER_DATA_LINE_END = "\n"

# The command line's options that the check reads or adds, as bytes, and how the line is cut into options. An option
# ends at a blank (OPTION_BLANKS), and the line at its line end (LINE_ENDINGS).
HOSTNAME_OPTION = b"hostname="
LOGGING_OPTION = b"enable_logging="
LOGGING_FILE_OPTION = b"enable_logging=file"
NETWORK_OPTION = b"network="
OPTION_SEPARATOR = b" "
OPTION_BLANKS = b" \t"
LINE_ENDINGS = b"\r\n"
CMDLINE_LINE_END = b"\n"
OPTION_PATTERN = re.compile(rb"([^ \t]+)([ \t]*)")

# How long the check waits for a name to answer GET PI_ROUTE, and how often it asks again, in seconds: `120` and `2`.
# The router learns the Pi's name with its DHCP request, which comes before the admin answers, and a resolver that has
# no answer for a name keeps that for a while, so the name is first asked for after the Pi booted anew.
NAME_WAIT_SECONDS = 120
NAME_POLL_SECONDS = 2
# How long the restore looks for a host the Pi answers at, in seconds: `120`.
LOCATE_WAIT_SECONDS = 120
# What the label the Pi's address is kept under is made of (address_label()): `next4.at-its-address`. It is no host the
# resolver knows, and testloop.addresses() never asks it (testloop.FIXED_ADDRESSES).
ADDRESS_LABEL_FORMAT = "%s.at-its-address"

# What a failure says of a Pi that gave no file: the test routes belong to a test build.
TEST_BUILD_HINT = ("the Pi has to run a test build (%s), as only its admin has the route %s; nothing on the card "
                   "changed" % (testloop.TEST_BUILD_COMMAND, FIRST_START_FILE_ROUTE))


class FirstStartFailed(testloop.TestLoopError):
    """A step of the imager-hostname check that did not hold, with what it found. Its message names files and never
    shows what one holds."""


def own_name_of(host):
    """The name of the test Pi HOST names, as tests/pi/pilock.py has it (pilock.pi_name()), such as `next4`. Raises
    FirstStartFailed where HOST names none."""
    name = pilock.pi_name(testloop.split_port(host)[0])
    if name is None:
        raise FirstStartFailed("%s names none of the test Pis (%s), so the check has no name to build its own from"
                               % (host, ", ".join(pilock.HOSTS)))
    return name


def choose_test_name(own_name):
    """The hostname the Pi called OWN_NAME takes in the check: TEST_NAME_PREFIX and OWN_NAME, such as `imager-next4`.
    Raises FirstStartFailed where that is no hostname (HOSTNAME_PATTERN) or is OWN_NAME."""
    name = TEST_NAME_PREFIX + own_name
    if HOSTNAME_PATTERN.fullmatch(name) is None or name == own_name:
        raise FirstStartFailed("%s is no hostname that differs from the Pi's own name, %s" % (name, own_name))
    return name


def host_with_name(host, name):
    """HOST, a name with its domain and an optional :PORT, with its first label replaced by NAME: the host the Pi
    answers at once it took NAME, so `next4.fritz.box` becomes `imager-next4.fritz.box`. Raises FirstStartFailed where
    HOST has no domain, which the router would answer for, and where it ends in `.local`, a name the Pi answers itself."""
    own, _ = testloop.split_port(host)
    _, dot, domain = own.partition(".")
    if not dot or not domain:
        raise FirstStartFailed("%s has no domain: name the Pi with the domain its router answers for, such as "
                               "next4.fritz.box" % host)
    if domain.rpartition(".")[2] == MDNS_LABEL:
        raise FirstStartFailed("%s is a .%s name, which the Pi answers itself and not its router: name the Pi with "
                               "the domain its router answers for" % (host, MDNS_LABEL))
    return "%s.%s%s" % (name, domain, host[len(own):])


def address_label(own_name):
    """The label the check keeps the address of the Pi called OWN_NAME under (testloop.FIXED_ADDRESSES)."""
    return ADDRESS_LABEL_FORMAT % own_name


def user_data_for(name, more_lines=()):
    """The `user-data` Raspberry Pi Imager writes for the hostname NAME, as bytes, followed by MORE_LINES, the lines of
    text another check has the Imager write after them, such as the user's (tests/pi/first_start_password.py)."""
    lines = (USER_DATA_HEADER, USER_DATA_HOSTNAME_FORMAT % name, USER_DATA_HOSTS_LINE) + tuple(more_lines)
    return "".join(line + USER_DATA_LINE_END for line in lines).encode("ascii")


def cmdline_for(original, network):
    """The `cmdline.txt` of the check made from ORIGINAL, the Pi's own, as bytes, or ABSENT where it has none: every
    `hostname=` option taken out, so the first start reads `user-data`; `enable_logging=file` added where the line has
    no `enable_logging=` option; and `network=NETWORK` added where it has no `network=` option and NETWORK is a value,
    which the first start would otherwise lose with `previously.cfg`. The blanks between the options that stay, the
    blanks at the ends and the line end stay as they were. Where there is no ORIGINAL the line holds the added options
    alone. Raises FirstStartFailed where ORIGINAL holds more than one line."""
    added_network = [NETWORK_OPTION + network.encode("utf-8")] if network else []
    if original is ABSENT:
        return OPTION_SEPARATOR.join([LOGGING_FILE_OPTION] + added_network) + CMDLINE_LINE_END
    body = original.rstrip(LINE_ENDINGS)
    if any(character in body for character in LINE_ENDINGS):
        raise FirstStartFailed("%s holds more than one line" % CMDLINE_FILE)
    line_end = original[len(body):]
    options = body.lstrip(OPTION_BLANKS)
    leading = body[:len(body) - len(options)]
    found = OPTION_PATTERN.findall(options)
    trailing = found[-1][1] if found else b""
    kept = [(option, blanks) for option, blanks in found if not option.startswith(HOSTNAME_OPTION)]
    text = leading + b"".join(option + (blanks if index + 1 < len(kept) else b"")
                              for index, (option, blanks) in enumerate(kept))
    names = [option for option, _ in kept]
    additions = [] if any(name.startswith(LOGGING_OPTION) for name in names) else [LOGGING_FILE_OPTION]
    if not any(name.startswith(NETWORK_OPTION) for name in names):
        additions += added_network
    for addition in additions:
        text += (OPTION_SEPARATOR if text.strip(OPTION_BLANKS) else b"") + addition
    return text + trailing + line_end


def planned_changes(originals, name, network, more_lines=()):
    """What the check changes on the card, in order, as (file, content) pairs where content is None for a removal: the
    command line made from the Pi's own (cmdline_for(), with NETWORK), `network-config` removed where the card has one,
    `user-data` as Imager writes it for NAME, with MORE_LINES after its own (user_data_for()), and `previously.cfg`
    removed. ORIGINALS holds the four files as read.
    Raises FirstStartFailed where a file is longer than the route takes back (FILE_BYTES_MAX), as the check could not
    put it back, and what cmdline_for() raises."""
    for file_name in FIRST_START_FILES:
        if originals[file_name] is not ABSENT and len(originals[file_name]) > FILE_BYTES_MAX:
            raise FirstStartFailed("%s holds more than %d bytes, which the route would not take back; nothing on the "
                                   "card changed" % (file_name, FILE_BYTES_MAX))
    changes = [(CMDLINE_FILE, cmdline_for(originals[CMDLINE_FILE], network))]
    if originals[NETWORK_CONFIG_FILE] is not ABSENT:
        changes.append((NETWORK_CONFIG_FILE, None))
    return changes + [(USER_DATA_FILE, user_data_for(name, more_lines)), (SETTINGS_FILE, None)]


def restore_plan(originals):
    """What puts the card back, in order (RESTORE_ORDER), as (file, content) pairs where content is None for a removal:
    all four files as ORIGINALS had them, also those the check did not reach, as a write that failed may have landed."""
    return [(file_name, originals[file_name]) for file_name in RESTORE_ORDER]


def files_differing(originals, found):
    """The names of the files, in RESTORE_ORDER, whose content in FOUND, as read back, is not the one in ORIGINALS."""
    return [file_name for file_name in RESTORE_ORDER if found[file_name] != originals[file_name]]


def file_query(route, file_name):
    """ROUTE with the query that names the file FILE_NAME."""
    return "%s?%s" % (route, urllib.parse.urlencode({NAME_QUERY: file_name}))


def hostname_lines(log):
    """The lines of LOG that tell what the Pi is called (HOSTNAME_LINE_MARK), at most HOSTNAME_LINES_QUOTED, as a failure
    quotes them."""
    return [line.strip() for line in log.splitlines() if HOSTNAME_LINE_MARK in line][:HOSTNAME_LINES_QUOTED]


def failure_text(failure):
    """What FAILURE, an exception, says: its message, or its type's name where it has none, as a KeyboardInterrupt has
    none."""
    return str(failure) or type(failure).__name__


class CardPi:
    """The Pi the check acts on, reached through the test build's admin. For the length of a `with` block it holds two
    entries in testloop.ALIASES, so that every request to the Pi's address or to its test name runs under the lease of
    the Pi, and one in testloop.FIXED_ADDRESSES, the address the Pi has when the block begins. The check changes the
    Pi's name, after which the router no longer answers for the old one, so the address is how the Pi is reached
    through the check's steps, and locate() finds a host that answers where the card has to be put back.

    OWN_HOST is the host the check was given, a test Pi's name with its domain, and RESTART_PI a function of a host that
    shuts NeXTSTEP down on it, restarts the Pi and returns once it has booted anew with its Workspace
    (checks.restart_pi()). The names are built before the Pi is touched, so a host the check cannot use refuses it at
    once (FirstStartFailed)."""

    def __init__(self, own_host, restart_pi):
        """The Pi named OWN_HOST, which is not reached yet."""
        self.own_host = own_host
        self.own_name = own_name_of(own_host)
        self.test_name = choose_test_name(self.own_name)
        self.test_host = host_with_name(own_host, self.test_name)
        self.address_host = address_label(self.own_name)
        self.restart_pi = restart_pi
        # The host the requests go to: the address the Pi had, until locate() finds another.
        self.current = self.address_host

    def __enter__(self):
        """Keeps the address OWN_HOST answers at and has the Pi's other hosts stand for OWN_HOST. Raises FirstStartFailed
        where OWN_HOST has no address that takes a connection."""
        try:
            testloop.FIXED_ADDRESSES[self.address_host] = testloop.answering_address(self.own_host)
        except OSError as failure:
            raise FirstStartFailed("%s does not answer, so the check has no address to keep: %s"
                                   % (self.own_host, failure)) from failure
        for host in (self.address_host, self.test_host):
            testloop.ALIASES[host] = self.own_host
        return self

    def __exit__(self, *exception):
        """Forgets the address, the aliases, and the sessions and answering addresses kept for the Pi's other hosts."""
        for host in (self.address_host, self.test_host):
            for table in (testloop.ALIASES, testloop.FIXED_ADDRESSES, testloop.SESSIONS, testloop.ANSWERING):
                table.pop(host, None)

    def read_file(self, file_name):
        """The bytes of the card's file FILE_NAME, or ABSENT where the card holds none. Raises what testloop.request()
        raises for any other answer, as a release build's admin gives, which has no such route."""
        try:
            return testloop.request(self.current, file_query(FIRST_START_FILE_ROUTE, file_name))
        except testloop.Refused as refused:
            if refused.status == http.HTTPStatus.NOT_FOUND and refused.reason == REASON_NO_FIRST_START_FILE:
                return ABSENT
            raise

    def write_file(self, file_name, content):
        """Replaces the card's file FILE_NAME with CONTENT, sent again where its answer got lost, as the same bytes make
        the same file. Raises FirstStartFailed where the answer does not say `ok`."""
        body = testloop.request(self.current, file_query(FIRST_START_FILE_ROUTE, file_name), content, "POST",
                                repeatable=True)
        self.require_ok(file_name, body)

    def remove_file(self, file_name):
        """Removes the card's file FILE_NAME, which the route does also where there is none. Raises FirstStartFailed
        where the answer does not say `ok`."""
        body = testloop.request(self.current, file_query(REMOVE_FIRST_START_FILE_ROUTE, file_name), b"", "POST",
                                repeatable=True)
        self.require_ok(file_name, body)

    @staticmethod
    def require_ok(file_name, body):
        """Raises FirstStartFailed unless BODY, the answer of a route that changes the file FILE_NAME, is a JSON object
        with `ok` true."""
        try:
            held = json.loads(body).get("ok") is True
        except (ValueError, AttributeError):
            held = False
        if not held:
            raise FirstStartFailed("the Pi did not take the change of %s" % file_name)

    def model(self):
        """The model the Pi's own name answers GET PI_ROUTE with (MODEL_MEMBER), None where it names none."""
        body, _ = testloop.exchange(self.own_host, PI_ROUTE)
        return json.loads(body).get(MODEL_MEMBER)

    def restart(self):
        """Shuts NeXTSTEP down and starts the Pi again, and returns once it has booted anew with its Workspace, as
        RESTART_PI does on the host the requests go to."""
        self.restart_pi(self.current)

    @staticmethod
    def answer_of(host):
        """What GET PI_ROUTE on HOST answers, parsed, from one attempt; None where it gets no answer, a refusal or no
        JSON object."""
        try:
            answer = json.loads(testloop.exchange(host, PI_ROUTE, repeatable=False)[0])
        except (testloop.TestLoopError, ValueError):
            return None
        return answer if isinstance(answer, dict) else None

    def wait_for_answer(self, host, problem):
        """What GET PI_ROUTE on HOST answers (answer_of()), asked every NAME_POLL_SECONDS for up to NAME_WAIT_SECONDS.
        Raises FirstStartFailed with PROBLEM, what did not happen, where none comes."""
        deadline = time.monotonic() + NAME_WAIT_SECONDS
        while True:
            answer = self.answer_of(host)
            if answer is not None:
                return answer
            if time.monotonic() >= deadline:
                raise FirstStartFailed("%s within %d s" % (problem, NAME_WAIT_SECONDS))
            time.sleep(NAME_POLL_SECONDS)

    def locate(self):
        """Finds the host the Pi answers at and has the requests go there: the address it had, its own name, and last
        the test name, which is asked only where neither of the others answers, as a name nobody answers for is kept
        by the resolver for a while. Asks every NAME_POLL_SECONDS for up to LOCATE_WAIT_SECONDS. Raises FirstStartFailed
        where none answers."""
        deadline = time.monotonic() + LOCATE_WAIT_SECONDS
        while True:
            for host in (self.address_host, self.own_host, self.test_host):
                if self.answer_of(host) is not None:
                    self.current = host
                    return
            if time.monotonic() >= deadline:
                raise FirstStartFailed("the Pi answered neither at the address it had nor under %s nor under %s "
                                       "within %d s" % (self.own_host, self.test_host, LOCATE_WAIT_SECONDS))
            time.sleep(NAME_POLL_SECONDS)

    def wait_for_test_name(self):
        """What GET PI_ROUTE answers under the test name, as a dict. Raises FirstStartFailed where it does not answer
        within NAME_WAIT_SECONDS (wait_for_answer())."""
        return self.wait_for_answer(self.test_host, "%s did not answer GET %s" % (self.test_host, PI_ROUTE))

    def wait_for_own_name(self):
        """What GET PI_ROUTE answers under the Pi's own name, as wait_for_test_name() does for the test name."""
        return self.wait_for_answer(self.own_host, "%s did not answer GET %s" % (self.own_host, PI_ROUTE))

    @staticmethod
    def sign_in_under(host):
        """Signs in to HOST with the Pi's own admin password, in a session of its own that it ends again, and checks
        that the admin holds it. Raises testloop.Refused where the admin refuses the password, and FirstStartFailed
        where it does not hold the session."""
        cookie = testloop.another_session(host)
        try:
            if not testloop.signed_in(host, cookie):
                raise FirstStartFailed("%s did not hold the session it handed out" % host)
        finally:
            with contextlib.suppress(testloop.TestLoopError):
                testloop.sign_out(host, cookie)

    def sign_in_as_test_name(self):
        """Signs in under the test name (sign_in_under())."""
        self.sign_in_under(self.test_host)

    def sign_in_as_own_name(self):
        """Signs in under the Pi's own name (sign_in_under())."""
        self.sign_in_under(self.own_host)

    def log_since_start(self):
        """The Pi's log from the banner of its last start on (testloop.log_since_start())."""
        return testloop.log_since_start(self.current)


def put_back(pi, file_name, content):
    """Writes CONTENT as the card's file FILE_NAME through PI, or removes the file where CONTENT is ABSENT."""
    if content is ABSENT:
        pi.remove_file(file_name)
    else:
        pi.write_file(file_name, content)


def read_card(pi):
    """The four files of the card as {name: bytes or ABSENT} (FIRST_START_FILES), read through PI. Raises
    FirstStartFailed, with TEST_BUILD_HINT, where one cannot be read, and where the card holds no `previously.cfg`, as
    the Pi's own next start is then a first start itself and the card could not be put back as it was; nothing has
    changed then."""
    try:
        files = {file_name: pi.read_file(file_name) for file_name in FIRST_START_FILES}
    except testloop.TestLoopError as failure:
        raise FirstStartFailed("the card's files could not be read: %s; %s" % (failure, TEST_BUILD_HINT)) from failure
    if files[SETTINGS_FILE] is ABSENT:
        raise FirstStartFailed("the card holds no %s, so the Pi's own next start is a first start and the card could "
                               "not be put back as it was; start the Pi once first; nothing on the card changed"
                               % SETTINGS_FILE)
    return files


def verify(pi, model, read_setting):
    """Whether the Pi PI, which has booted anew, took its test name: the test name answers GET PI_ROUTE with MODEL, the
    Pi's own admin password signs in there, `previously.cfg` holds `hostname=NAME` (READ_SETTING, a function of a
    settings file's bytes and a key, gives the key's value), and the log since the start holds the kernel's first start
    line. Every step is tried, so a failure also says what held. Returns what PI_ROUTE answered and the seconds until it
    did. Raises FirstStartFailed with every step that did not hold."""
    problems = []
    answer, seconds = None, 0
    started = time.monotonic()
    try:
        answer = pi.wait_for_test_name()
        seconds = time.monotonic() - started
        if answer.get(MODEL_MEMBER) != model:
            problems.append("%s answers with another model than the Pi had" % pi.test_host)
        pi.sign_in_as_test_name()
    except testloop.TestLoopError as failure:
        problems.append(str(failure))
    try:
        settings = pi.read_file(SETTINGS_FILE)
        if settings is ABSENT or read_setting(settings, HOSTNAME_SETTING) != pi.test_name:
            problems.append("%s does not hold %s=%s" % (SETTINGS_FILE, HOSTNAME_SETTING, pi.test_name))
        log = pi.log_since_start()
        line = FIRST_START_LINE_FORMAT % pi.test_name
        if line not in log:
            quoted = hostname_lines(log)
            problems.append('the log since the start has no line "%s"%s'
                            % (line, "; it has: %s" % " | ".join(quoted) if quoted else ""))
    except testloop.TestLoopError as failure:
        problems.append(str(failure))
    if problems:
        raise FirstStartFailed("; ".join(problems))
    return answer, seconds


def restore(pi, originals, note):
    """Puts the card back as ORIGINALS had it through PI, which has to reach the Pi (locate()): each file on its own, in
    RESTORE_ORDER, so one that fails does not keep the others from going back; then a start; then each file is read back
    and compared (files_differing()), and the Pi's own name has to answer and take the Pi's own admin password. Says
    what it does through NOTE. Returns what did not hold, each beginning with the name of the file or the step, and
    empty where all did. It raises nothing for a step that fails, and a Pi that cannot be reached is a problem of every
    file at once, not a wait for each."""
    problems = []
    unrestored = []

    def attempt(step, action):
        """Runs ACTION, adds STEP and what went wrong to PROBLEMS where it fails, and says whether it held."""
        try:
            action()
        except (testloop.TestLoopError, testloop.NoLease, OSError) as failure:
            problems.append("%s: %s" % (step, failure))
            return False
        return True

    note("the card's files go back")
    if not attempt("the Pi was not reached", pi.locate):
        return problems + ["%s could not be put back" % file_name for file_name in RESTORE_ORDER]
    for file_name, content in restore_plan(originals):
        if not attempt(file_name, lambda: put_back(pi, file_name, content)):
            unrestored.append(file_name)
    note("the Pi starts again with its own files")
    attempt("the start", pi.restart)
    if attempt("the Pi was not reached after the start", pi.locate):
        found = dict(originals)
        for file_name in RESTORE_ORDER:
            if file_name not in unrestored:
                attempt(file_name, lambda: found.update({file_name: pi.read_file(file_name)}))
        problems += ["%s on the card is not as it was" % file_name for file_name in files_differing(originals, found)
                     if file_name not in unrestored]
    attempt("the Pi's own name", pi.wait_for_own_name)
    attempt("signing in under the Pi's own name", pi.sign_in_as_own_name)
    return problems + ["%s could not be put back" % file_name for file_name in unrestored]


def result_text(pi, answer, seconds):
    """The check's line for a Pi that took its test name: where the name answered and how soon, what GET PI_ROUTE
    answered there, which goes into the issue, and that the Pi's own files are back and its own name answers again."""
    return ('the Pi took %s from %s at its first start: %s answered GET %s %d s after it booted anew, signed in with '
            'the Pi\'s own admin password, %s holds %s=%s, the log since the start holds "%s"; %s answered: %s; the '
            'card\'s files are back as they were, and %s answers and signs in again'
            % (pi.test_name, USER_DATA_FILE, pi.test_host, PI_ROUTE, seconds, SETTINGS_FILE, HOSTNAME_SETTING,
               pi.test_name, FIRST_START_LINE_FORMAT % pi.test_name, PI_ROUTE, json.dumps(answer, sort_keys=True),
               pi.own_host))


def run(pi, read_setting, note):
    """The check on PI, a CardPi or a stand-in with its methods: reads the card, changes it, starts the Pi, verifies the
    first start (verify()), and puts the card back (restore()). Says each step through NOTE, a function of a line of
    text. READ_SETTING, a function of the bytes of a settings file and a key, gives the key's value as text, or None.

    Returns the check's line (result_text()). Raises FirstStartFailed, before anything changes, where the card cannot
    be read or holds a file that could not be put back (planned_changes()); with what verify() finds where the first
    start did not hold; and, after the restore, with every file that could not be put back and every step of the
    restore that failed. The card is put back after every failure from the first change on, a KeyboardInterrupt
    included."""
    note("%s reads the files of its card" % pi.own_host)
    originals = read_card(pi)
    model = pi.model()
    changes = planned_changes(originals, pi.test_name, read_setting(originals[SETTINGS_FILE], NETWORK_SETTING))
    outcome = None
    try:
        for file_name, content in changes:
            note("%s %s" % ("removing" if content is None else "writing", file_name))
            put_back(pi, file_name, content)
        note("%s starts again and takes the name %s from %s" % (pi.own_host, pi.test_name, USER_DATA_FILE))
        pi.restart()
        outcome = verify(pi, model, read_setting)
    except BaseException as failure:
        outcome = failure
        raise
    finally:
        problems = restore(pi, originals, note)
        if problems:
            raise FirstStartFailed("the Pi's own files could not all be put back: %s%s" % (
                "; ".join(problems), "; before that: %s" % failure_text(outcome)
                if isinstance(outcome, BaseException) else ""))
    return result_text(pi, *outcome)


def check(own_host, restart_pi, read_setting, note):
    """The imager-hostname check on the test Pi OWN_HOST: a CardPi (RESTART_PI says how it starts again) and run() on it
    with READ_SETTING and NOTE. Returns the check's line. Raises FirstStartFailed where the Pi's names cannot be built
    or the Pi gives no address, before it is touched, and what run() raises."""
    with CardPi(own_host, restart_pi) as pi:
        return run(pi, read_setting, note)

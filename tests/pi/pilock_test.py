#!/usr/bin/env python3
"""Tests of pilock.py: the order of the queue, the lease that runs out, a lock
left by an older tool, a ticket that nobody renews, a wait that runs out or is
interrupted and leaves the queue without its ticket, a release by a session
that does not hold the Pi, and the "run" command that holds a Pi only for the
length of one command, as long as the lease that command may extend lasts.

    python3 tests/pi/pilock_test.py

Every test works in its own temporary folder instead of /tmp/pi-locks. The
waits are shortened, and a test that has to see something happen waits for
it rather than for a span of time, so the tests take a few seconds together.
"""

import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest

import pilock

# How often a waiting caller looks again in these tests, in seconds: `0.05`.
QUICK_POLL_SECONDS = 0.05
# How often a test looks whether what it waits for has happened, in seconds:
# `0.01`. A look checks a file or a process, which costs next to nothing.
LOOK_SECONDS = 0.01
# A lease that has run out already: one second in the past, expressed in minutes: `-1 / 60`.
EXPIRED_LEASE_MINUTES = -1.0 / 60.0
# A lease long enough that it never runs out during a test, in minutes: `10`.
LONG_LEASE_MINUTES = 10.0
# How long a test waits for a Pi it expects not to get, in seconds:
# `QUICK_POLL_SECONDS`, so the caller looks once more before it gives up.
# Nothing frees the Pi meanwhile, so a longer wait would show nothing more.
SHORT_WAIT_SECONDS = QUICK_POLL_SECONDS
# How long a test waits for a Pi it expects to get, or for anything else it
# expects to happen, before it fails, in seconds: `5`.
GENEROUS_WAIT_SECONDS = 5.0
# The exit status of the command that fails in the "run" tests: `7`. Any status
# other than `0` and pilock's own exit codes would do; this one shows that
# "run" passes the command's status through rather than one of its own.
FAILING_COMMAND_STATUS = 7
# An executable that does not exist, so starting it raises in the "run" tests.
MISSING_EXECUTABLE = "/nonexistent/pilock-test-command"
# The name of the session that "run" acts for in these tests.
RUNNER = "runner"
# The name of a session that holds a Pi before "run" asks for it.
HOLDER = "holder"
# The name of a session that waits for another Pi, whose ticket a test expects to stay in the queue.
BYSTANDER = "bystander"
# A lease that a quick command ends within, in minutes: one second, `1 / 60`.
SHORT_LEASE_MINUTES = 1.0 / 60.0
# The grace period between SIGTERM and SIGKILL in these tests, in seconds: `0.2`.
QUICK_GRACE_SECONDS = 0.2
# A lease no longer than QUICK_GRACE_SECONDS, in minutes: `0.2 / 60`. "run"
# keeps the grace before a lease's end for stopping its command, so under this
# lease it stops the command as soon as it has started it.
STOPPING_LEASE_MINUTES = QUICK_GRACE_SECONDS / pilock.SECONDS_PER_MINUTE
# How long a command sleeps that "run" has to stop, in seconds: `5`.
LONG_COMMAND_SECONDS = 5.0
# How long a command takes that ends within SHORT_LEASE_MINUTES, in seconds: `0.2`.
QUICK_COMMAND_SECONDS = 0.2
# The lease a test's command extends its own to, in minutes: two seconds, `2 / 60`. It ends a second after
# SHORT_LEASE_MINUTES would have and well before LONG_COMMAND_SECONDS.
EXTENDED_LEASE_MINUTES = 2.0 / 60.0
# How long "run" may take at most to stop a command under
# STOPPING_LEASE_MINUTES, in seconds: `3`, well below LONG_COMMAND_SECONDS and
# below a STOP_GRACE_SECONDS of LONG_COMMAND_SECONDS.
STOP_BOUND_SECONDS = 3.0
# How long the SIGKILL of test_stop_waits_for_the_group_after_sigkill takes to
# arrive, in seconds: `0.1`, far longer than "stop" takes when it does not wait.
KILL_DELAY_SECONDS = 0.1
# next4 by the longer name its router gives it, whose first label pilock.py leases.
FULL_NAME = "next4.fritz.box"
# An address, which names no test Pi.
PI_ADDRESS = "192.168.178.44"


def alive(pid):
    """True while the process PID exists and is not a zombie, as ps reports
    it. A zombie has ended and only waits for its parent to read its status."""
    state = subprocess.run(["ps", "-o", "stat=", "-p", str(pid)], capture_output=True, text=True).stdout.strip()
    return bool(state) and not state.startswith("Z")


def kill_quietly(pid):
    """Sends SIGKILL to the process PID, which a failed test may leave
    running; a process that is gone already is fine."""
    with contextlib.suppress(ProcessLookupError, PermissionError):
        os.kill(pid, pilock.signal.SIGKILL)


class PiLockTest(unittest.TestCase):
    """The queue and the leases of pilock.py."""

    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="pilock-test-")
        self.addCleanup(shutil.rmtree, self.root, True)
        pilock.POLL_SECONDS = QUICK_POLL_SECONDS
        self.addCleanup(setattr, pilock, "STOP_GRACE_SECONDS", pilock.STOP_GRACE_SECONDS)
        pilock.STOP_GRACE_SECONDS = QUICK_GRACE_SECONDS

    def acquire(self, who, host=pilock.ANY_HOST, lease=LONG_LEASE_MINUTES, wait=GENEROUS_WAIT_SECONDS):
        """Asks for a Pi as WHO and returns the host or None. WAIT is GENEROUS_WAIT_SECONDS for a Pi the test
        expects to get and SHORT_WAIT_SECONDS for one it expects not to get."""
        return pilock.acquire(self.root, who, host, lease, wait)

    def release(self, host, who):
        """Releases HOST as WHO with the token of its current lease."""
        owner = pilock.read_owner(self.root, host)
        token = owner["token"] if owner is not None and owner["who"] == who else None
        return pilock.release(self.root, host, who, token)

    def token(self, host):
        """The token of HOST's current lease, or None while nobody holds it."""
        owner = pilock.read_owner(self.root, host)
        return None if owner is None else owner["token"]

    def run_command(self, command, host="next4", wait=GENEROUS_WAIT_SECONDS):
        """Runs COMMAND as RUNNER under a lease of HOST and returns its exit
        status, or None when HOST was not free within WAIT, which is
        SHORT_WAIT_SECONDS for a Pi the test expects not to get."""
        return pilock.run(self.root, RUNNER, host, LONG_LEASE_MINUTES, wait, command)

    def main(self, arguments):
        """Runs pilock's command line on ARGUMENTS against this test's folder;
        returns the exit status and what was written to stderr."""
        self.addCleanup(setattr, pilock, "LOCK_ROOT", pilock.LOCK_ROOT)
        pilock.LOCK_ROOT = self.root
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            status = pilock.main(arguments)
        return status, errors.getvalue()

    def python(self, source):
        """A command that runs the Python SOURCE with this interpreter."""
        return [sys.executable, "-c", source]

    def wait_until(self, condition):
        """Waits until CONDITION, a function without arguments, returns
        true, looking every LOOK_SECONDS; fails the test after
        GENEROUS_WAIT_SECONDS."""
        deadline = time.monotonic() + GENEROUS_WAIT_SECONDS
        while not condition():
            self.assertLess(time.monotonic(), deadline, "what the test waits for did not happen")
            threading.Event().wait(LOOK_SECONDS)

    def ignore_sigterm(self):
        """Makes the commands this test starts ignore SIGTERM from their first
        instruction on, since a command inherits a signal its parent ignores;
        the test's own handling comes back afterwards."""
        previous = pilock.signal.signal(pilock.signal.SIGTERM, pilock.signal.SIG_IGN)
        self.addCleanup(pilock.signal.signal, pilock.signal.SIGTERM, previous)

    def hold_the_other_pis(self, *named):
        """Lets a session of its own hold each Pi of HOSTS but the NAMED ones,
        so a caller that asks for any Pi waits for one of the NAMED."""
        for host in pilock.HOSTS:
            if host not in named:
                self.assertEqual(self.acquire("holder of " + host, host=host), host)

    def test_each_caller_gets_a_pi_of_its_own_until_none_is_left(self):
        taken = [self.acquire("caller %d" % index) for index in range(len(pilock.HOSTS))]
        self.assertEqual(set(taken), set(pilock.HOSTS))
        self.assertIsNone(self.acquire("one too many", wait=SHORT_WAIT_SECONDS))

    def test_the_whole_first_label_names_the_pi(self):
        self.assertEqual(pilock.pi_name("next500.fritz.box"), "next500")
        self.assertEqual(pilock.pi_name("next5.fritz.box"), "next5")
        self.assertIsNone(pilock.pi_name("next50.fritz.box"))

    def test_the_cm4_cannot_take_a_second_slot_while_next4_is_held(self):
        self.assertEqual(self.acquire(HOLDER, host="next4"), "next4")
        for host in ("nextcm4.local", "nextcm4.fritz.box"):
            self.assertEqual(pilock.holder(self.root, host), HOLDER)
            with self.assertRaises(ValueError):
                pilock.try_acquire_lease(self.root, "other", host, LONG_LEASE_MINUTES)
            self.assertIsNone(pilock.read_owner(self.root, host))

    def test_a_session_holds_one_pi_at_most(self):
        self.assertIsNotNone(self.acquire("greedy"))
        self.assertIsNone(self.acquire("greedy", wait=SHORT_WAIT_SECONDS))
        self.assertIsNotNone(self.acquire("other"))

    def test_a_lease_longer_than_the_longest_is_cut(self):
        self.acquire("long", host="next4", lease=4 * pilock.MAX_LEASE_MINUTES)
        left = pilock.read_owner(self.root, "next4")["until"] - pilock.now()
        self.assertLessEqual(left, pilock.MAX_LEASE_MINUTES * pilock.SECONDS_PER_MINUTE)
        self.assertTrue(pilock.extend(self.root, "next4", "long", self.token("next4"), 4 * pilock.MAX_LEASE_MINUTES))
        left = pilock.read_owner(self.root, "next4")["until"] - pilock.now()
        self.assertLessEqual(left, pilock.MAX_LEASE_MINUTES * pilock.SECONDS_PER_MINUTE)

    def test_release_hands_the_pi_to_the_next(self):
        host = self.acquire("first", host="next4")
        self.assertIsNone(self.acquire("second", host="next4", wait=SHORT_WAIT_SECONDS))
        self.assertIsNone(self.release(host, "first"))
        self.assertEqual(self.acquire("second", host="next4"), "next4")

    def test_a_release_by_another_name_leaves_the_lease_and_names_the_holder(self):
        self.acquire(HOLDER, host="next4")
        self.assertEqual(self.release("next4", "intruder"), HOLDER)
        self.assertEqual(pilock.read_owner(self.root, "next4")["who"], HOLDER)
        status, errors = self.main(["release", "next4", "--who", "intruder"])
        self.assertEqual(status, pilock.EXIT_NOT_HOLDER)
        self.assertIn(HOLDER, errors)
        self.assertEqual(pilock.read_owner(self.root, "next4")["who"], HOLDER)

    def test_a_release_needs_the_current_lease_token(self):
        self.acquire(HOLDER, host="next4")
        owner = pilock.read_owner(self.root, "next4")
        status, _ = self.main(["release", "next4", "--who", HOLDER])
        self.assertEqual(status, pilock.EXIT_NOT_HOLDER)
        self.assertEqual(pilock.read_owner(self.root, "next4"), owner)
        status, _ = self.main(["release", "next4", "--who", HOLDER, "--token", "wrong"])
        self.assertEqual(status, pilock.EXIT_NOT_HOLDER)
        self.assertEqual(pilock.read_owner(self.root, "next4"), owner)
        status, _ = self.main(["release", "next4", "--who", HOLDER, "--token", owner["token"]])
        self.assertEqual(status, 0)
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_a_release_without_a_name_is_refused(self):
        self.acquire(HOLDER, host="next4")
        with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):
            self.main(["release", "next4"])
        self.assertEqual(pilock.read_owner(self.root, "next4")["who"], HOLDER)

    def test_acquire_rejects_a_success_after_the_wait_deadline(self):
        clock = [0.0]
        real_now = pilock.now
        real_sleep = pilock.time.sleep
        real_acquire = pilock.try_acquire_lease
        self.addCleanup(setattr, pilock, "now", real_now)
        self.addCleanup(setattr, pilock.time, "sleep", real_sleep)
        self.addCleanup(setattr, pilock, "try_acquire_lease", real_acquire)
        self.addCleanup(setattr, pilock, "POLL_SECONDS", pilock.POLL_SECONDS)

        def late_acquire(*arguments):
            return ("next4", "late") if clock[0] > SHORT_WAIT_SECONDS else None

        pilock.now = lambda: clock[0]
        pilock.time.sleep = lambda seconds: clock.__setitem__(0, clock[0] + seconds)
        pilock.try_acquire_lease = late_acquire
        pilock.POLL_SECONDS = 3 * SHORT_WAIT_SECONDS / 4
        self.assertIsNone(pilock.acquire_lease(self.root, RUNNER, "next4", LONG_LEASE_MINUTES, SHORT_WAIT_SECONDS))

    def test_run_does_not_start_the_command_while_the_pi_is_busy(self):
        self.acquire(HOLDER, host="next4")
        marker = os.path.join(self.root, "ran")
        command = self.python("open(%r, 'w').close()" % marker)
        self.assertIsNone(self.run_command(command, wait=SHORT_WAIT_SECONDS))
        status, errors = self.main(["run", "--who", RUNNER, "--host", "next4", "--wait", str(SHORT_WAIT_SECONDS), "--"] + command)
        self.assertEqual(status, pilock.EXIT_BUSY)
        self.assertIn("did not run", errors)
        self.assertFalse(os.path.exists(marker))
        self.assertEqual(pilock.read_owner(self.root, "next4")["who"], HOLDER)

    def test_run_starts_the_command_only_once_the_lease_is_held(self):
        owner_file = os.path.join(self.root, "next4", pilock.OWNER_FILE)
        source = "import json, sys; sys.exit(0 if json.load(open(%r))['who'] == %r else 1)" % (owner_file, RUNNER)
        self.assertEqual(self.run_command(self.python(source)), 0)

    def test_run_does_not_use_a_new_owners_lease(self):
        marker = os.path.join(self.root, "old-command-done")
        real_popen = pilock.subprocess.Popen
        self.addCleanup(setattr, pilock.subprocess, "Popen", real_popen)

        def replace_owner(*arguments, **named):
            process = real_popen(*arguments, **named)
            owner = pilock.read_owner(self.root, "next4")
            owner["until"] = pilock.now() - 1
            with open(os.path.join(self.root, "next4", pilock.OWNER_FILE), "w", encoding="utf-8") as handle:
                json.dump(owner, handle)
            self.assertEqual(self.acquire("other", host="next4"), "next4")
            return process

        pilock.subprocess.Popen = replace_owner
        source = "import time; time.sleep(%r); open(%r, 'w').close()" % (QUICK_COMMAND_SECONDS, marker)
        status = pilock.run(self.root, RUNNER, "next4", SHORT_LEASE_MINUTES, GENEROUS_WAIT_SECONDS, self.python(source))
        self.assertEqual(status, pilock.EXIT_LEASE_EXPIRED)
        self.assertFalse(os.path.exists(marker))

    def test_run_passes_the_exit_status_of_the_command_through(self):
        self.assertEqual(self.run_command(self.python("raise SystemExit(%d)" % FAILING_COMMAND_STATUS)), FAILING_COMMAND_STATUS)
        self.assertEqual(self.run_command(self.python("pass")), 0)

    def test_a_release_error_does_not_change_the_command_status(self):
        real_release = pilock.release
        self.addCleanup(setattr, pilock, "release", real_release)

        def failing_release(*arguments):
            raise OSError("release failed")

        pilock.release = failing_release
        status, errors = self.main(["run", "--who", RUNNER, "--host", "next4", "--wait", str(GENEROUS_WAIT_SECONDS),
                                    "--"] + self.python("raise SystemExit(%d)" % FAILING_COMMAND_STATUS))
        self.assertEqual(status, FAILING_COMMAND_STATUS)
        self.assertIn("release failed", errors)
        self.assertNotIn("cannot start", errors)

    def test_run_stops_children_when_the_command_exits(self):
        child_pid = os.path.join(self.root, "child-pid")
        child = self.python("import time; time.sleep(%r)" % LONG_COMMAND_SECONDS)
        source = "import subprocess; open(%r, 'w').write(str(subprocess.Popen(%r).pid))" % (child_pid, child)
        self.assertEqual(self.run_command(self.python(source)), 0)
        with open(child_pid, encoding="utf-8") as handle:
            pid = int(handle.read())
        self.addCleanup(kill_quietly, pid)
        self.assertFalse(alive(pid))

    def test_run_gives_children_the_full_stop_grace(self):
        cleaned = os.path.join(self.root, "child-cleaned")
        child_source = (
            "import signal, time\n"
            "def clean(*_):\n"
            "    time.sleep(%r)\n"
            "    open(%r, 'w').close()\n"
            "    raise SystemExit(0)\n"
            "signal.signal(signal.SIGTERM, clean)\n"
            "print('ready', flush=True)\n"
            "signal.pause()\n"
        ) % (QUICK_COMMAND_SECONDS / 2, cleaned)
        child = self.python(child_source)
        source = "import subprocess; child = subprocess.Popen(%r, stdout=subprocess.PIPE); child.stdout.readline()" % child
        self.assertEqual(self.run_command(self.python(source)), 0)
        self.assertTrue(os.path.exists(cleaned))

    def test_stop_waits_for_the_group_after_sigkill(self):
        child_source = (
            "import signal\n"
            "signal.signal(signal.SIGTERM, signal.SIG_IGN)\n"
            "print('ready', flush=True)\n"
            "signal.pause()\n"
        )
        child = self.python(child_source)
        source = "import subprocess; child = subprocess.Popen(%r, stdout=subprocess.PIPE); child.stdout.readline()" % child
        process = pilock.subprocess.Popen(self.python(source), start_new_session=True)
        process.wait()
        real_killpg = pilock.os.killpg
        self.addCleanup(setattr, pilock.os, "killpg", real_killpg)
        timers = []

        def delayed_killpg(group, sent_signal):
            if sent_signal != pilock.signal.SIGKILL:
                real_killpg(group, sent_signal)
                return
            timer = threading.Timer(KILL_DELAY_SECONDS, real_killpg, args=(group, sent_signal))
            timers.append(timer)
            timer.start()

        pilock.os.killpg = delayed_killpg
        started = pilock.now()
        # No grace, so the SIGKILL goes out at once and only its delay is waited for.
        pilock.stop(process, 0.0)
        took = pilock.now() - started
        for timer in timers:
            timer.join()
        self.assertGreaterEqual(took, KILL_DELAY_SECONDS / 2)

    def test_run_releases_its_lease_after_a_failing_command(self):
        self.run_command(self.python("raise SystemExit(%d)" % FAILING_COMMAND_STATUS))
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_run_releases_its_lease_when_the_command_cannot_start(self):
        with self.assertRaises(OSError):
            self.run_command([MISSING_EXECUTABLE])
        self.assertIsNone(pilock.read_owner(self.root, "next4"))
        status, errors = self.main(["run", "--who", RUNNER, "--host", "next4", "--", MISSING_EXECUTABLE])
        self.assertEqual(status, pilock.EXIT_COMMAND_NOT_STARTED)
        self.assertIn(MISSING_EXECUTABLE, errors)
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_a_stale_run_does_not_release_a_new_lease_with_the_same_name(self):
        real_stop = pilock.stop
        self.addCleanup(setattr, pilock, "stop", real_stop)
        stopped = threading.Event()
        finish = threading.Event()

        def delayed_stop(process, grace_seconds=None):
            real_stop(process, grace_seconds)
            stopped.set()
            finish.wait(GENEROUS_WAIT_SECONDS)

        pilock.stop = delayed_stop
        result = []
        worker = threading.Thread(target=lambda: result.append(pilock.run(
            self.root, RUNNER, "next4", STOPPING_LEASE_MINUTES, GENEROUS_WAIT_SECONDS,
            self.python("import time; time.sleep(%r)" % LONG_COMMAND_SECONDS))))
        worker.start()
        self.addCleanup(worker.join, GENEROUS_WAIT_SECONDS)
        self.addCleanup(finish.set)
        self.assertTrue(stopped.wait(GENEROUS_WAIT_SECONDS))
        # The stale run has not released yet, so its lease is still on file, up to its end.
        stale_lease = pilock.read_owner(self.root, "next4")
        self.wait_until(lambda: pilock.has_run_out(stale_lease))
        self.assertEqual(self.acquire(RUNNER, host="next4"), "next4")
        new_lease = pilock.read_owner(self.root, "next4")
        finish.set()
        worker.join(GENEROUS_WAIT_SECONDS)
        self.assertFalse(worker.is_alive())
        self.assertEqual(result, [pilock.EXIT_LEASE_EXPIRED])
        self.assertEqual(pilock.read_owner(self.root, "next4"), new_lease)

    def run_under_lease(self, source, lease_minutes):
        """Runs the Python SOURCE as RUNNER under a lease of LEASE_MINUTES on
        next4; returns the exit status, the seconds it took, and stderr."""
        errors = io.StringIO()
        started = pilock.now()
        with contextlib.redirect_stderr(errors):
            status = pilock.run(self.root, RUNNER, "next4", lease_minutes, GENEROUS_WAIT_SECONDS, self.python(source))
        return status, pilock.now() - started, errors.getvalue()

    def test_run_stops_a_command_that_outlives_its_lease(self):
        status, took, errors = self.run_under_lease("import time; time.sleep(%r)" % LONG_COMMAND_SECONDS,
                                                    STOPPING_LEASE_MINUTES)
        self.assertEqual(status, pilock.EXIT_LEASE_EXPIRED)
        self.assertLess(took, STOP_BOUND_SECONDS)
        self.assertIn("next4", errors)
        self.assertIn("lease", errors)
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def extending_command(self, after_seconds, marker):
        """Python source that waits QUICK_COMMAND_SECONDS, gives RUNNER's lease of next4 EXTENDED_LEASE_MINUTES from
        then with the token "run" passes in TOKEN_VARIABLE, sleeps AFTER_SECONDS and creates the file MARKER. It exits
        with FAILING_COMMAND_STATUS where the extension is refused."""
        return (
            "import os, sys, time\n"
            "sys.path.insert(0, %r)\n"
            "import pilock\n"
            "time.sleep(%r)\n"
            "if not pilock.extend(%r, 'next4', %r, os.environ[pilock.TOKEN_VARIABLE], %r):\n"
            "    raise SystemExit(%d)\n"
            "time.sleep(%r)\n"
            "open(%r, 'w').close()\n"
        ) % (os.path.dirname(os.path.abspath(pilock.__file__)), QUICK_COMMAND_SECONDS, self.root, RUNNER,
             EXTENDED_LEASE_MINUTES, FAILING_COMMAND_STATUS, after_seconds, marker)

    def test_run_follows_a_lease_its_command_extends(self):
        marker = os.path.join(self.root, "extended-command-done")
        first_lease_seconds = SHORT_LEASE_MINUTES * pilock.SECONDS_PER_MINUTE
        status, took, errors = self.run_under_lease(self.extending_command(first_lease_seconds, marker),
                                                    SHORT_LEASE_MINUTES)
        self.assertEqual(status, 0)
        self.assertTrue(os.path.exists(marker))
        self.assertGreater(took, first_lease_seconds)
        self.assertEqual(errors, "")
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_run_stops_a_command_at_the_end_of_the_lease_it_extended(self):
        marker = os.path.join(self.root, "outlived-command-done")
        status, took, errors = self.run_under_lease(self.extending_command(LONG_COMMAND_SECONDS, marker),
                                                    SHORT_LEASE_MINUTES)
        self.assertEqual(status, pilock.EXIT_LEASE_EXPIRED)
        self.assertGreater(took, SHORT_LEASE_MINUTES * pilock.SECONDS_PER_MINUTE)
        self.assertLess(took, LONG_COMMAND_SECONDS)
        self.assertFalse(os.path.exists(marker))
        self.assertIn("lease", errors)
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_run_kills_a_command_that_ignores_the_stop_request(self):
        self.ignore_sigterm()
        status, took, _ = self.run_under_lease("import time; time.sleep(%r)" % LONG_COMMAND_SECONDS, STOPPING_LEASE_MINUTES)
        self.assertEqual(status, pilock.EXIT_LEASE_EXPIRED)
        self.assertLess(took, STOP_BOUND_SECONDS)

    def test_run_shortens_the_stop_grace_to_the_lease_left(self):
        pilock.STOP_GRACE_SECONDS = LONG_COMMAND_SECONDS
        self.ignore_sigterm()
        status, took, _ = self.run_under_lease("import time; time.sleep(%r)" % LONG_COMMAND_SECONDS, STOPPING_LEASE_MINUTES)
        self.assertEqual(status, pilock.EXIT_LEASE_EXPIRED)
        self.assertLess(took, STOP_BOUND_SECONDS)

    def test_run_leaves_a_command_alone_that_ends_within_its_lease(self):
        marker = os.path.join(self.root, "done")
        source = "import time; time.sleep(%r); open(%r, 'w').close(); raise SystemExit(%d)" % (
            QUICK_COMMAND_SECONDS, marker, FAILING_COMMAND_STATUS)
        status, _, errors = self.run_under_lease(source, SHORT_LEASE_MINUTES)
        self.assertEqual(status, FAILING_COMMAND_STATUS)
        self.assertTrue(os.path.exists(marker))
        self.assertEqual(errors, "")

    def test_run_on_the_command_line_takes_the_command_after_the_separator(self):
        status, _ = self.main(["run", "--who", RUNNER, "--host", "next4", "--wait", str(GENEROUS_WAIT_SECONDS), "--"]
                              + self.python("raise SystemExit(%d)" % FAILING_COMMAND_STATUS))
        self.assertEqual(status, FAILING_COMMAND_STATUS)
        self.assertIsNone(pilock.read_owner(self.root, "next4"))

    def test_run_stops_and_releases_on_runner_signals(self):
        environment = os.environ.copy()
        environment["PYTHONPATH"] = os.path.dirname(pilock.__file__)
        runner_source = (
            "import pilock, sys; pilock.LOCK_ROOT = %r; sys.exit(pilock.main(sys.argv[1:]))" % self.root
        )

        def kill_group(group):
            with contextlib.suppress(ProcessLookupError, PermissionError):
                os.killpg(group, pilock.signal.SIGKILL)

        for interrupted in pilock.INTERRUPTING_SIGNALS:
            with self.subTest(signal=interrupted):
                ready = os.path.join(self.root, "ready-%d" % interrupted)
                child_source = (
                    "import os, time; open(%r, 'w').write(str(os.getpid())); time.sleep(%r)"
                ) % (ready, LONG_COMMAND_SECONDS)
                runner = pilock.subprocess.Popen(
                    [sys.executable, "-c", runner_source, "run", "--who", RUNNER, "--host", "next4",
                     "--wait", str(GENEROUS_WAIT_SECONDS), "--"] + self.python(child_source), env=environment)
                self.addCleanup(lambda process=runner: process.kill() if process.poll() is None else None)
                # The child creates the file before it writes its number into it.
                self.wait_until(lambda: (os.path.exists(ready) and os.path.getsize(ready) > 0) or runner.poll() is not None)
                self.assertTrue(os.path.exists(ready))
                with open(ready, encoding="utf-8") as handle:
                    child = int(handle.read())
                self.addCleanup(kill_group, child)
                runner.send_signal(interrupted)
                self.assertEqual(pilock.exit_status(runner.wait(timeout=GENEROUS_WAIT_SECONDS)),
                                 pilock.exit_status(-interrupted))
                self.assertIsNone(pilock.read_owner(self.root, "next4"))
                self.assertFalse(alive(child))

    def test_run_stops_a_command_whose_start_a_signal_interrupts(self):
        ready = os.path.join(self.root, "ready")
        real_popen = pilock.subprocess.Popen
        self.addCleanup(setattr, pilock.subprocess, "Popen", real_popen)
        started = []

        def signalled_popen(*arguments, **named):
            """Starts the command as Popen does, with SIGTERM sent to "run" just before; later calls, such as the ps
            of stop(), start as they are."""
            if started:
                return real_popen(*arguments, **named)
            os.kill(os.getpid(), pilock.signal.SIGTERM)
            process = real_popen(*arguments, **named)
            started.append(process.pid)
            self.addCleanup(kill_quietly, process.pid)
            return process

        pilock.subprocess.Popen = signalled_popen
        source = "import os, time; open(%r, 'w').write(str(os.getpid())); time.sleep(%r)" % (ready, LONG_COMMAND_SECONDS)
        self.assertEqual(self.run_command(self.python(source)), pilock.exit_status(-pilock.signal.SIGTERM))
        self.assertIsNone(pilock.read_owner(self.root, "next4"))
        self.assertFalse(alive(started[0]))

    def test_a_later_any_caller_leaves_the_host_an_earlier_ticket_needs(self):
        self.acquire("holder", host="next4")
        self.acquire("holder five", host="next5")
        # A single try keeps its ticket, as a session that still waits does.
        self.assertIsNone(pilock.try_acquire_lease(self.root, "early", "next4", LONG_LEASE_MINUTES))
        self.release("next4", "holder")
        self.release("next5", "holder five")
        lease = pilock.try_acquire_lease(self.root, "late", pilock.ANY_HOST, LONG_LEASE_MINUTES)
        self.assertIsNotNone(lease)
        self.assertEqual(lease[0], "next5")

    def test_the_longest_waiting_caller_comes_first(self):
        self.acquire("holder", host="next4")
        self.acquire("holder five", host="next5")
        self.hold_the_other_pis("next4", "next5")
        order = []

        def wait_as(who):
            order.append((who, pilock.acquire(self.root, who, pilock.ANY_HOST, LONG_LEASE_MINUTES, GENEROUS_WAIT_SECONDS)))

        def waiting(who):
            """True once WHO has its ticket in the queue."""
            return os.path.exists(pilock.ticket_path(self.root, who))

        late = threading.Thread(target=wait_as, args=("late",))
        early = threading.Thread(target=wait_as, args=("early",))
        early.start()
        self.wait_until(lambda: waiting("early"))
        late.start()
        self.wait_until(lambda: waiting("late"))
        self.release("next4", "holder")
        early.join()
        self.assertEqual([who for who, _ in order], ["early"])
        self.release("next5", "holder five")
        late.join()
        self.assertEqual([who for who, _ in order], ["early", "late"])

    def test_an_expired_lease_goes_to_a_waiting_caller(self):
        self.acquire("forgetful", host="next4", lease=EXPIRED_LEASE_MINUTES)
        self.assertEqual(self.acquire("waiting", host="next4"), "next4")
        self.assertEqual(pilock.read_owner(self.root, "next4")["who"], "waiting")

    def test_holder_names_the_session_whose_lease_has_time_left(self):
        self.assertIsNone(pilock.holder(self.root, "next4"))
        self.acquire(HOLDER, host="next4")
        self.assertEqual(pilock.holder(self.root, "next4"), HOLDER)
        self.assertEqual(pilock.holder(self.root, FULL_NAME), HOLDER)
        self.assertIsNone(pilock.holder(self.root, PI_ADDRESS))
        self.acquire("forgetful", host="next5", lease=EXPIRED_LEASE_MINUTES)
        self.assertIsNone(pilock.holder(self.root, "next5"))

    def test_extend_keeps_a_pi_past_its_first_lease(self):
        self.acquire("owner", host="next4", lease=LONG_LEASE_MINUTES)
        self.assertTrue(pilock.extend(self.root, "next4", "owner", self.token("next4"), LONG_LEASE_MINUTES))
        self.assertIsNone(self.acquire("other", host="next4", wait=SHORT_WAIT_SECONDS))

    def test_extend_refuses_another_name_a_wrong_token_and_a_lease_that_ran_out(self):
        self.acquire(HOLDER, host="next4")
        before = pilock.read_owner(self.root, "next4")
        self.assertFalse(pilock.extend(self.root, "next4", "intruder", before["token"], LONG_LEASE_MINUTES))
        self.assertFalse(pilock.extend(self.root, "next4", HOLDER, "wrong", LONG_LEASE_MINUTES))
        self.assertFalse(pilock.extend(self.root, "next4", HOLDER, None, LONG_LEASE_MINUTES))
        self.assertEqual(pilock.read_owner(self.root, "next4"), before)
        self.acquire("forgetful", host="next5", lease=EXPIRED_LEASE_MINUTES)
        self.assertFalse(pilock.extend(self.root, "next5", "forgetful", self.token("next5"), LONG_LEASE_MINUTES))
        self.assertEqual(self.acquire("waiting", host="next5"), "next5")

    def test_extend_on_the_command_line_needs_the_holders_name_and_token(self):
        self.acquire(HOLDER, host="next4")
        before = pilock.read_owner(self.root, "next4")
        status, errors = self.main(["extend", "next4", "--who", "intruder", "--token", before["token"]])
        self.assertEqual(status, pilock.EXIT_NOT_HOLDER)
        self.assertIn(HOLDER, errors)
        status, _ = self.main(["extend", "next4", "--who", HOLDER])
        self.assertEqual(status, pilock.EXIT_NOT_HOLDER)
        self.assertEqual(pilock.read_owner(self.root, "next4"), before)
        status, _ = self.main(["extend", "next4", "--who", HOLDER, "--token", before["token"]])
        self.assertEqual(status, 0)
        self.assertGreater(pilock.read_owner(self.root, "next4")["until"], before["until"])

    def test_extend_never_exposes_a_partial_owner_file(self):
        self.acquire("owner", host="next4")
        before = pilock.read_owner(self.root, "next4")
        real_dump = pilock.json.dump
        self.addCleanup(setattr, pilock.json, "dump", real_dump)
        paused = threading.Event()
        resume = threading.Event()

        def partial_dump(owner, handle):
            handle.write("{")
            handle.flush()
            paused.set()
            resume.wait(GENEROUS_WAIT_SECONDS)
            handle.seek(0)
            handle.truncate()
            real_dump(owner, handle)

        pilock.json.dump = partial_dump
        worker = threading.Thread(target=pilock.extend,
                                  args=(self.root, "next4", "owner", before["token"], LONG_LEASE_MINUTES))
        worker.start()
        self.addCleanup(worker.join, GENEROUS_WAIT_SECONDS)
        self.addCleanup(resume.set)
        self.assertTrue(paused.wait(GENEROUS_WAIT_SECONDS))
        self.assertEqual(pilock.read_owner(self.root, "next4"), before)
        resume.set()
        worker.join(GENEROUS_WAIT_SECONDS)
        self.assertFalse(worker.is_alive())
        after = pilock.read_owner(self.root, "next4")
        self.assertEqual((after["who"], after["token"]), (before["who"], before["token"]))

    def test_a_lock_without_this_tools_owner_file_expires_after_the_legacy_lease(self):
        folder = os.path.join(self.root, "next4")
        os.makedirs(folder)
        with open(os.path.join(folder, pilock.OWNER_FILE), "w", encoding="utf-8") as handle:
            handle.write("an older session\n")
        owner = pilock.read_owner(self.root, "next4")
        self.assertEqual(owner["who"], "an older session")
        self.assertGreater(owner["until"], pilock.now())
        past = pilock.now() - 2 * pilock.LEGACY_LEASE_MINUTES * pilock.SECONDS_PER_MINUTE
        os.utime(os.path.join(folder, pilock.OWNER_FILE), (past, past))
        self.assertEqual(self.acquire("new", host="next4"), "next4")

    def test_ticket_paths_do_not_collide_after_name_normalization(self):
        self.assertNotEqual(pilock.ticket_path(self.root, "a b"), pilock.ticket_path(self.root, "a?b"))

    def waiting_sessions(self):
        """The names of the sessions with a ticket in the queue, oldest first."""
        return [who for _, who, _ in pilock.queue(self.root)]

    def test_a_wait_that_runs_out_takes_its_own_ticket_out_of_the_queue(self):
        self.acquire(HOLDER, host="next4")
        self.acquire("holder five", host="next5")
        self.assertIsNone(pilock.try_acquire_lease(self.root, BYSTANDER, "next5", LONG_LEASE_MINUTES))
        self.assertIsNone(self.acquire("gone", host="next4", wait=SHORT_WAIT_SECONDS))
        self.assertEqual(self.waiting_sessions(), [BYSTANDER])
        self.release("next4", HOLDER)
        self.assertIsNotNone(pilock.try_acquire_lease(self.root, "next", "next4", LONG_LEASE_MINUTES))

    def test_an_interrupted_wait_takes_its_own_ticket_out_of_the_queue(self):
        self.acquire(HOLDER, host="next4")
        self.acquire("holder five", host="next5")
        self.assertIsNone(pilock.try_acquire_lease(self.root, BYSTANDER, "next5", LONG_LEASE_MINUTES))
        environment = os.environ.copy()
        environment["PYTHONPATH"] = os.path.dirname(pilock.__file__)
        waiter_source = "import pilock, sys; pilock.LOCK_ROOT = %r; sys.exit(pilock.main(sys.argv[1:]))" % self.root
        for interrupted in pilock.INTERRUPTING_SIGNALS:
            with self.subTest(signal=interrupted):
                waiter = pilock.subprocess.Popen(
                    [sys.executable, "-c", waiter_source, "acquire", "--who", "gone", "--host", "next4",
                     "--wait", str(GENEROUS_WAIT_SECONDS)], env=environment, stderr=subprocess.DEVNULL)
                self.addCleanup(lambda process=waiter: process.kill() if process.poll() is None else None)
                self.wait_until(lambda: "gone" in self.waiting_sessions() or waiter.poll() is not None)
                self.assertIsNone(waiter.poll())
                waiter.send_signal(interrupted)
                self.assertNotEqual(waiter.wait(timeout=GENEROUS_WAIT_SECONDS), 0)
                self.assertEqual(self.waiting_sessions(), [BYSTANDER])
                self.assertEqual(pilock.read_owner(self.root, "next4")["who"], HOLDER)

    def test_a_ticket_nobody_renews_stops_blocking_the_queue(self):
        self.acquire("holder", host="next4")
        # A single try keeps its ticket, as the ticket of a session that was killed while it waited stays.
        self.assertIsNone(pilock.try_acquire_lease(self.root, "gone", "next4", LONG_LEASE_MINUTES))
        ticket = pilock.ticket_path(self.root, "gone")
        with open(ticket, encoding="utf-8") as handle:
            content = json.load(handle)
        content["taken"] = pilock.now() - 1
        with open(ticket, "w", encoding="utf-8") as handle:
            json.dump(content, handle)
        past = pilock.now() - 2 * pilock.TICKET_LIFETIME_SECONDS
        os.utime(ticket, (past, past))
        self.release("next4", "holder")
        self.assertEqual(self.acquire("alive", host="next4"), "next4")


if __name__ == "__main__":
    unittest.main()

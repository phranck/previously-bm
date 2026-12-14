#!/usr/bin/env python3
"""Shares the test Pis between sessions: first come, first served, with a lease.

    pilock.py run --who NAME --host next4|next5|next500 [--lease MINUTES] [--wait SECONDS] -- COMMAND ...
    pilock.py acquire --who NAME [--host next4|next5|next500|any] [--lease MINUTES] [--wait SECONDS]
    pilock.py release HOST --who NAME [--token TOKEN]
    pilock.py extend HOST --who NAME [--token TOKEN] [--lease MINUTES]
    pilock.py status

"run" is the way to use a Pi for one command, such as a deploy: it acquires
HOST as "acquire" does, starts COMMAND only once the lease is held, releases
the lease afterwards even when COMMAND fails, and exits with COMMAND's exit
status. Without the lease within --wait seconds, COMMAND does not start and
"run" exits 3. When COMMAND cannot be started at all, "run" exits 127. "run"
never extends its lease, but COMMAND may, with "extend" and the lease token
"run" passes it in PILOCK_TOKEN, and "run" then keeps it running until the
extended lease's end. A COMMAND still running when the lease is about to run
out gets SIGTERM, then SIGKILL, and "run" exits 5.

"acquire" prints the host and lease token it got and exits 0, or exits 3 after
--wait seconds without one. A wait that ends without a lease, because its time
ran out or SIGTERM, SIGINT or SIGHUP interrupted it, takes its own ticket out
of the queue, so a session that no longer waits keeps nobody from a Pi; when
it asks again, it queues behind those that waited meanwhile. A Pi is held for
one run: the lease runs out after --lease minutes (15 by default) and the next
one in the queue takes it over, so a session that forgot to release never
blocks the others. Whoever holds a Pi releases it after each run and acquires
again for the next one.

"release" gives HOST back only for the session and lease token that hold it.
A different NAME or TOKEN leaves the lease in place, names the holder, and
exits 4. TOKEN may be omitted only for a legacy lease that has none.

"extend" gives the session and lease token that hold HOST --lease minutes more
from now, at most MAX_LEASE_MINUTES, for a run that waits on somebody at the
Pi. A different NAME or TOKEN, or a lease that ran out, leaves the lease as it
is and exits 4.

The state is a folder per Pi in /tmp/pi-locks (the directory itself is the
lock, "mkdir" being atomic) holding an "owner" file, and a ticket file per
waiting session in /tmp/pi-locks/.queue.
"""

import argparse
import contextlib
import fcntl
import json
import os
import shutil
import signal
import subprocess
import sys
import time
import uuid

LOCK_ROOT = "/tmp/pi-locks"
QUEUE_FOLDER = ".queue"
MUTEX_FILE = ".mutex"
OWNER_FILE = "owner"
# The test Pis, by the first label of the name each answers to: `next4`, the
# Pi 4; `next5`, the Pi 5; `next500`, the Pi 500 (Ethernet, no display
# attached). pi_name() compares the whole label, so `next500` never stands
# for `next5`. A session that asks for ANY_HOST may get any of them.
HOSTS = ("next4", "next5", "next500")
# The CM4 shares next4's reservation. Never offer it as another slot to "any".
CM4_HOSTS = ("nextcm4.local", "nextcm4.fritz.box")
ANY_HOST = "any"
# The environment variable through which "run" gives its command its lease token.
TOKEN_VARIABLE = "PILOCK_TOKEN"
# How long a Pi is held when the caller names no lease, in minutes: `15`.
DEFAULT_LEASE_MINUTES = 15.0
# The longest lease a caller gets, asked for or extended, in minutes: `15`. A
# longer one is cut to this, so one session cannot keep a Pi from the others
# beyond a single run.
MAX_LEASE_MINUTES = 15.0
# The lease given to a lock made without this tool (a plain text owner file), in
# minutes from when the file was written: `15`.
LEGACY_LEASE_MINUTES = 15.0
# How long a ticket outlives the last call of its session, in seconds: `300`.
# A wait that ends takes its ticket out itself (acquire_lease()), so this
# clears only the ticket of a session that was killed while it waited.
TICKET_LIFETIME_SECONDS = 300.0
# The signals that interrupt a wait for a Pi and a command "run" runs: SIGTERM,
# SIGINT and SIGHUP. acquire_lease() takes the waiting session's ticket out of
# the queue before such a signal takes its course, and run() stops its command
# and releases its lease.
INTERRUPTING_SIGNALS = (signal.SIGTERM, signal.SIGINT, signal.SIGHUP)
# How often "acquire" looks again while it waits, in seconds: `0.1`. A look reads
# and writes a few small files on the local disk, so a waiting session takes a
# Pi within a tenth of a second of its release.
POLL_SECONDS = 0.1
# How long "acquire" waits by default before it gives up for this call, in seconds: `120`.
DEFAULT_WAIT_SECONDS = 120.0
# The exit code of "acquire" and "run" when no Pi was free within the wait: `3`.
# "run" has not started its command when it exits with this.
EXIT_BUSY = 3
# The exit code of "release" when somebody other than --who holds the Pi: `4`.
# The lease stays in place, and the message on stderr names its holder.
EXIT_NOT_HOLDER = 4
# The exit code of "run" when its command could not be started at all, for
# example because the executable does not exist: `127`, the shell's code for
# the same case. The lease is released before "run" exits.
EXIT_COMMAND_NOT_STARTED = 127
# What a shell adds to the number of the signal that ended a command to form
# its exit status: `128`. "run" exits with this sum when a signal ends its
# command, as a shell would, since subprocess reports such a command with the
# negative signal number instead.
SIGNAL_EXIT_BASE = 128
# The exit code of "run" when the lease ran out before its command ended: `5`.
# "run" has stopped the command, and the message on stderr names the host.
EXIT_LEASE_EXPIRED = 5
# How long "run" gives its command to end after SIGTERM before it sends
# SIGKILL, in seconds: `10`. The SIGTERM goes out this long before the lease
# runs out, so the SIGKILL lands no later than the lease's end and the command
# never touches the Pi after the lease is gone.
STOP_GRACE_SECONDS = 10.0
# How often "stop" checks whether the command's process group still exists, in seconds: `0.05`.
STOP_POLL_SECONDS = 0.05
# The argument that ends pilock's own options on the command line of "run",
# so everything after it is the command, its options included.
COMMAND_SEPARATOR = "--"
# Seconds in one minute: `60`. Leases are given in minutes and stored as seconds since 1970.
SECONDS_PER_MINUTE = 60.0


def now():
    """The time in seconds since 1970."""
    return time.time()


class CommandNotStarted(OSError):
    """The operating system could not start the command."""


class CommandInterrupted(Exception):
    """The signal NUMBER that asks run to stop its command and exit."""

    def __init__(self, number):
        super().__init__(number)
        self.number = number


class Mutex:
    """A short exclusive section over the whole state, so two callers never
    decide on the same Pi at once."""

    def __init__(self, root):
        os.makedirs(os.path.join(root, QUEUE_FOLDER), exist_ok=True)
        self._handle = open(os.path.join(root, MUTEX_FILE), "w")

    def __enter__(self):
        fcntl.flock(self._handle, fcntl.LOCK_EX)
        return self

    def __exit__(self, *_):
        fcntl.flock(self._handle, fcntl.LOCK_UN)
        self._handle.close()


def read_owner(root, host):
    """Who holds HOST, until when, and with which lease token, as a dict, or
    None if nobody does. A lock without this tool's JSON counts as held for
    LEGACY_LEASE_MINUTES from when its owner file was written and has no token."""
    folder = os.path.join(root, host)
    if not os.path.isdir(folder):
        return None
    path = os.path.join(folder, OWNER_FILE)
    try:
        with open(path, encoding="utf-8") as handle:
            text = handle.read().strip()
        written = os.path.getmtime(path)
    except OSError:
        text, written = "", os.path.getmtime(folder)
    try:
        owner = json.loads(text)
        token = owner.get("token")
        return {"who": str(owner["who"]), "until": float(owner["until"]),
                "token": None if token is None else str(token)}
    except (ValueError, KeyError, TypeError):
        return {"who": text or "unknown", "until": written + LEGACY_LEASE_MINUTES * SECONDS_PER_MINUTE,
                "token": None}


def write_owner(root, host, owner):
    """Writes OWNER atomically as HOST's owner file."""
    folder = os.path.join(root, host)
    path = os.path.join(folder, OWNER_FILE)
    temporary = os.path.join(folder, "%s.%s.tmp" % (OWNER_FILE, uuid.uuid4().hex))
    try:
        with open(temporary, "w", encoding="utf-8") as handle:
            json.dump(owner, handle)
        os.replace(temporary, path)
    except BaseException:
        with contextlib.suppress(OSError):
            os.remove(temporary)
        raise


def has_run_out(owner):
    """True once the lease OWNER, as read_owner() gives it, has no time left."""
    return owner["until"] <= now()


def pi_name(host):
    """The name of the test Pi HOST names, as HOSTS gives it, or None where it
    names none. HOST is that name or a longer one whose first label it is,
    such as `next4.fritz.box`, which is how a router names the Pi; an address
    names no test Pi. Only the exact CM4_HOSTS share next4's lease."""
    if host in CM4_HOSTS:
        return "next4"
    name = host.partition(".")[0]
    return name if name in HOSTS else None


def holder(root, host):
    """The name of the session that holds the test Pi HOST (pi_name()) with
    time left on its lease, or None where nobody does, the lease ran out, or
    HOST names no test Pi. tests/pi/testloop.py lets only this session act on
    the Pi, and tests/pi/dialogwatch.py answers this session's dialogs later."""
    name = pi_name(host)
    owner = None if name is None else read_owner(root, name)
    if owner is None or has_run_out(owner):
        return None
    return owner["who"]


def free_hosts(root, wanted):
    """The hosts of WANTED that nobody holds, those whose lease ran out
    included; the lock of such a host is removed."""
    free = []
    for host in wanted:
        owner = read_owner(root, host)
        if owner is not None and has_run_out(owner):
            remove_lock(root, host)
            owner = None
        if owner is None:
            free.append(host)
    return free


def remove_lock(root, host):
    """Removes the lock folder of HOST (only a name from HOSTS, only below ROOT)."""
    if host not in HOSTS:
        raise ValueError("not a test Pi: %r" % host)
    shutil.rmtree(os.path.join(root, host), ignore_errors=True)


def queue(root):
    """The waiting tickets, oldest first, as (taken, who, host); tickets of
    sessions that stopped asking are removed."""
    folder = os.path.join(root, QUEUE_FOLDER)
    tickets = []
    for name in os.listdir(folder):
        path = os.path.join(folder, name)
        try:
            with open(path, encoding="utf-8") as handle:
                ticket = json.load(handle)
            if now() - os.path.getmtime(path) > TICKET_LIFETIME_SECONDS:
                os.remove(path)
                continue
            tickets.append((float(ticket["taken"]), str(ticket["who"]), str(ticket["host"])))
        except (OSError, ValueError, KeyError):
            continue
    return sorted(tickets)


def ticket_path(root, who):
    """The stable ticket file of session WHO, distinct from every other name."""
    return os.path.join(root, QUEUE_FOLDER, uuid.uuid5(uuid.NAMESPACE_OID, who).hex)


def capped(lease_minutes):
    """LEASE_MINUTES, but at most MAX_LEASE_MINUTES."""
    return min(lease_minutes, MAX_LEASE_MINUTES)


def try_acquire_lease(root, who, host, lease_minutes):
    """Gives WHO a Pi if one is free and no earlier ticket wants it. Returns
    (host, lease token), or None. WHO keeps its ticket until it gets one and
    gets none while it already holds one."""
    # Direct callers must use the same lock names as the CLI, including for the CM4.
    if host != ANY_HOST and host not in HOSTS:
        raise ValueError("not a lease slot: %r" % host)
    wanted = HOSTS if host == ANY_HOST else (host,)
    with Mutex(root):
        free_hosts(root, HOSTS)
        if any((read_owner(root, held) or {}).get("who") == who for held in HOSTS):
            # A session holds one Pi at most, so the others are not kept from theirs.
            return None
        path = ticket_path(root, who)
        if os.path.exists(path):
            with open(path, encoding="utf-8") as handle:
                taken = json.load(handle)["taken"]
        else:
            taken = now()
        with open(path, "w", encoding="utf-8") as handle:
            json.dump({"taken": taken, "who": who, "host": host}, handle)
        free = free_hosts(root, wanted)
        ahead = [(t, w, h) for t, w, h in queue(root) if w != who and t < taken]
        available = list(free)
        for _, _, earlier_host in ahead:
            for candidate in available:
                if earlier_host in (candidate, ANY_HOST):
                    available.remove(candidate)
                    break
        for host_free in available:
            token = uuid.uuid4().hex
            os.makedirs(os.path.join(root, host_free))
            write_owner(root, host_free, {"who": who, "until": now() + capped(lease_minutes) * SECONDS_PER_MINUTE,
                                          "token": token})
            os.remove(path)
            return host_free, token
    return None


def try_acquire(root, who, host, lease_minutes):
    """Gives WHO a Pi if one is free; returns its host or None."""
    lease = try_acquire_lease(root, who, host, lease_minutes)
    return None if lease is None else lease[0]


def withdraw_ticket(root, who):
    """Takes WHO's ticket out of the queue, where it has one, and leaves every
    other ticket and every lease as it is."""
    with Mutex(root), contextlib.suppress(FileNotFoundError):
        os.remove(ticket_path(root, who))


@contextlib.contextmanager
def signals_held():
    """Holds back INTERRUPTING_SIGNALS while the body runs and yields the list
    of the signal numbers that arrived meanwhile, oldest first, so the body can
    see them between two steps and stop where its state is whole. On the way
    out the handlers in place before come back and the first held signal is
    sent again, so it ends the process, raises KeyboardInterrupt, or does
    whatever else its handler does, only once the body has finished. A signal
    that is ignored stays ignored. Python permits signal handlers only in the
    main thread, so in any other thread nothing is held and the list stays
    empty."""
    held = []
    previous = {}

    def hold(number, _frame):
        """Adds the signal NUMBER to HELD."""
        held.append(number)

    try:
        for number in INTERRUPTING_SIGNALS:
            if signal.getsignal(number) != signal.SIG_IGN:
                previous[number] = signal.signal(number, hold)
    except ValueError:
        pass
    try:
        yield held
    finally:
        for number, handler in previous.items():
            signal.signal(number, handler)
        if held:
            signal.raise_signal(held[0])


def acquire_lease(root, who, host, lease_minutes, wait_seconds):
    """Waits up to WAIT_SECONDS for a Pi; returns (host, lease token) or None.
    A wait that ends without a lease, because its time ran out, a signal of
    INTERRUPTING_SIGNALS arrived (signals_held()) or anything raised, takes
    WHO's ticket out of the queue (withdraw_ticket()), so a session that no
    longer waits keeps nobody else from a Pi. Such a signal also gives back a
    lease got in the same step, and then takes its course once the ticket is
    gone."""
    deadline = now() + wait_seconds
    with signals_held() as held:
        lease = None
        try:
            while not held:
                lease = try_acquire_lease(root, who, host, lease_minutes)
                current = now()
                if lease is not None and (current > deadline or held):
                    release(root, lease[0], who, lease[1])
                    lease = None
                if lease is not None or current >= deadline:
                    break
                time.sleep(min(POLL_SECONDS, deadline - current))
        finally:
            if lease is None:
                withdraw_ticket(root, who)
        return lease


def acquire(root, who, host, lease_minutes, wait_seconds):
    """Waits up to WAIT_SECONDS for a Pi; returns its name or None."""
    lease = acquire_lease(root, who, host, lease_minutes, wait_seconds)
    return None if lease is None else lease[0]


def release(root, host, who, token=None):
    """Gives HOST back only for WHO and the lease TOKEN. Returns None when HOST
    is free afterwards, or the holder's name and leaves the lease in place when
    the name or token does not match. TOKEN may be omitted only for a legacy
    lease that has none."""
    with Mutex(root):
        free_hosts(root, (host,))
        owner = read_owner(root, host)
        if owner is not None and (owner["who"] != who or owner["token"] != token):
            return owner["who"]
        remove_lock(root, host)
    return None


def exit_status(returncode):
    """The exit status a shell would report for a command that ended with
    the subprocess RETURNCODE: the code itself, or SIGNAL_EXIT_BASE plus the
    signal number for a command a signal ended (a negative RETURNCODE)."""
    return SIGNAL_EXIT_BASE - returncode if returncode < 0 else returncode


def group_running(process):
    """True while at least one non-zombie member of PROCESS's process group exists."""
    listing = subprocess.check_output(["ps", "-eo", "pid=,pgid=,stat="], text=True)
    for line in listing.splitlines():
        _, group, state = line.split(None, 2)
        if int(group) == process.pid and not state.startswith("Z"):
            return True
    return False


def stop(process, grace_seconds=None):
    """Ends the process group of PROCESS: SIGTERM first, then, after up to
    GRACE_SECONDS or STOP_GRACE_SECONDS, SIGKILL to whatever is left. Returns
    once PROCESS and every member of its group have ended."""
    if grace_seconds is None:
        grace_seconds = STOP_GRACE_SECONDS
    deadline = time.monotonic() + grace_seconds
    with contextlib.suppress(ProcessLookupError):
        os.killpg(process.pid, signal.SIGTERM)
    while group_running(process):
        process.poll()
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            break
        time.sleep(min(STOP_POLL_SECONDS, remaining))
    if group_running(process):
        with contextlib.suppress(ProcessLookupError):
            os.killpg(process.pid, signal.SIGKILL)
    while group_running(process):
        process.poll()
        time.sleep(STOP_POLL_SECONDS)
    process.wait()


def matching_owner(root, host, who, token):
    """HOST's unexpired owner when both WHO and TOKEN match it, else None."""
    owner = read_owner(root, host)
    if owner is None or has_run_out(owner) or owner["who"] != who or owner["token"] != token:
        return None
    return owner


def lease_matches(root, host, who, token):
    """True while WHO and TOKEN hold HOST's unexpired lease."""
    return matching_owner(root, host, who, token) is not None


def seconds_until_lease_end(root, host, who, token):
    """Seconds left in the lease WHO and TOKEN hold on HOST, else zero."""
    owner = matching_owner(root, host, who, token)
    return max(0.0, owner["until"] - now()) if owner is not None else 0.0


def seconds_until_stop(root, host, who, token):
    """Seconds until WHO and TOKEN must stop their command on HOST."""
    return max(0.0, seconds_until_lease_end(root, host, who, token) - STOP_GRACE_SECONDS)


def wait_within_lease(process, root, host, who, token):
    """Waits for PROCESS while WHO and TOKEN hold HOST's lease, and returns its
    return code. Each time the wait reaches the lease's end, the end is read
    again, so time the command added with extend() under the same name and
    token keeps it running. Raises subprocess.TimeoutExpired once no more
    than STOP_GRACE_SECONDS are left of the lease (seconds_until_stop())."""
    while True:
        try:
            return process.wait(timeout=seconds_until_stop(root, host, who, token))
        except subprocess.TimeoutExpired:
            if seconds_until_stop(root, host, who, token) <= 0:
                raise


def run(root, who, host, lease_minutes, wait_seconds, command):
    """Runs COMMAND (a list of the program and its arguments) while WHO holds
    HOST, and returns its exit status. Waits for HOST as "acquire" does, in
    the same queue; returns None without starting COMMAND when HOST is not
    held within WAIT_SECONDS, so a command that exits with EXIT_BUSY itself
    is not taken for a busy Pi.

    COMMAND runs in a process group of its own, with the lease token in
    TOKEN_VARIABLE. When it is still running STOP_GRACE_SECONDS before the
    lease runs out, the group is stopped as stop() does, a line on stderr
    names the host and the lease, and the result is EXIT_LEASE_EXPIRED. "run"
    never extends its lease, but COMMAND may, with extend() and that token,
    and the end that counts is the one the owner file holds at that moment
    (wait_within_lease()). The group is
    stopped the same way when "run" itself is interrupted by SIGTERM, SIGINT
    or SIGHUP, also by one that arrives while the command starts. The lease is
    released afterwards in every case, also when COMMAND fails or cannot be
    started; the OSError of a command that cannot be started is passed on to
    the caller."""
    lease = acquire_lease(root, who, host, lease_minutes, wait_seconds)
    if lease is None:
        return None
    token = lease[1]
    previous_handlers = {}
    try:
        if not lease_matches(root, host, who, token):
            return EXIT_LEASE_EXPIRED
        environment = os.environ.copy()
        environment[TOKEN_VARIABLE] = token
        # The command once it runs, None before. A signal that arrives before it runs is kept in held_back and acted
        # on once it runs, since raising inside Popen would lose a command already forked.
        process = None
        held_back = []

        def handle_signal(number, _frame):
            """Raises the interruption that stops the command and releases its lease, or keeps NUMBER in HELD_BACK
            while the command is not running yet."""
            if process is None:
                held_back.append(number)
                return
            raise CommandInterrupted(number)

        def stop_command():
            """Stops the command's group without going past its lease, where the command runs."""
            if process is not None:
                stop(process, min(STOP_GRACE_SECONDS, seconds_until_lease_end(root, host, who, token)))

        # The handlers are in place before the command starts, so no signal reaches "run" while its command runs
        # unhandled, which would end "run" and leave the command running with the lease still on file.
        try:
            for interrupted in INTERRUPTING_SIGNALS:
                previous_handlers[interrupted] = signal.signal(interrupted, handle_signal)
        except ValueError:
            # Python permits signal handlers only in the main thread.
            pass
        try:
            # A group of its own lets stop() reach the command's children too.
            try:
                process = subprocess.Popen(command, start_new_session=True, env=environment)
            except OSError as error:
                raise CommandNotStarted(*error.args) from error
            if held_back:
                raise CommandInterrupted(held_back[0])
            result = exit_status(wait_within_lease(process, root, host, who, token))
            stop_command()
            return result
        except CommandInterrupted as interrupted:
            stop_command()
            return exit_status(-interrupted.number)
        except subprocess.TimeoutExpired:
            stop_command()
            print("lease of %s for %s ran out; the command was stopped" % (host, who), file=sys.stderr)
            return EXIT_LEASE_EXPIRED
        except BaseException:
            stop_command()
            raise
    finally:
        for interrupted in previous_handlers:
            signal.signal(interrupted, signal.SIG_IGN)
        try:
            holder = release(root, host, who, token)
            if holder is not None:
                print("lease of %s ran out during the command; %s holds it now" % (host, holder), file=sys.stderr)
        except OSError as error:
            print("cannot release %s for %s: %s" % (host, who, error), file=sys.stderr)
        finally:
            for interrupted, previous in previous_handlers.items():
                signal.signal(interrupted, previous)


def extend(root, host, who, token, lease_minutes):
    """Lets WHO keep HOST for LEASE_MINUTES more from now, at most
    MAX_LEASE_MINUTES, while WHO and the lease TOKEN hold HOST's lease with
    time left (matching_owner()). Returns True when the lease was extended, and
    False when it was not, which leaves the lease as it was, so a lease that
    ran out still goes to the next ticket."""
    with Mutex(root):
        if matching_owner(root, host, who, token) is None:
            return False
        write_owner(root, host, {"who": who,
                                 "until": now() + capped(lease_minutes) * SECONDS_PER_MINUTE,
                                 "token": token})
    return True


def status(root):
    """One line per Pi and per waiting ticket, for people."""
    lines = []
    with Mutex(root):
        for host in HOSTS:
            owner = read_owner(root, host)
            if owner is None:
                lines.append("%s: free" % host)
            else:
                left = max(0.0, owner["until"] - now()) / SECONDS_PER_MINUTE
                lines.append("%s: %s, %.1f min left" % (host, owner["who"], left))
        for taken, who, host in queue(root):
            lines.append("waiting: %s for %s, %.0f s" % (who, host, now() - taken))
    return lines


def main(arguments):
    """Runs the command in ARGUMENTS (see the module's docstring)."""
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    take = commands.add_parser("acquire")
    take.add_argument("--who", required=True)
    take.add_argument("--host", default=ANY_HOST, choices=HOSTS + (ANY_HOST,))
    take.add_argument("--lease", type=float, default=DEFAULT_LEASE_MINUTES)
    take.add_argument("--wait", type=float, default=DEFAULT_WAIT_SECONDS)
    hold = commands.add_parser("run")
    hold.add_argument("--who", required=True)
    # The command names its Pi itself, so "run" locks exactly that one and never "any".
    hold.add_argument("--host", required=True, choices=HOSTS)
    hold.add_argument("--lease", type=float, default=DEFAULT_LEASE_MINUTES)
    hold.add_argument("--wait", type=float, default=DEFAULT_WAIT_SECONDS)
    hold.add_argument("command_line", metavar="COMMAND", nargs=argparse.REMAINDER)
    give = commands.add_parser("release")
    give.add_argument("host", choices=HOSTS)
    give.add_argument("--who", required=True)
    give.add_argument("--token")
    more = commands.add_parser("extend")
    more.add_argument("host", choices=HOSTS)
    more.add_argument("--who", required=True)
    more.add_argument("--token")
    more.add_argument("--lease", type=float, default=DEFAULT_LEASE_MINUTES)
    commands.add_parser("status")
    parsed = parser.parse_args(arguments)
    os.makedirs(LOCK_ROOT, exist_ok=True)
    if parsed.command == "run":
        command = parsed.command_line[1:] if parsed.command_line[:1] == [COMMAND_SEPARATOR] else parsed.command_line
        if not command:
            hold.error("a command is needed after %s" % COMMAND_SEPARATOR)
        try:
            status_code = run(LOCK_ROOT, parsed.who, parsed.host, parsed.lease, parsed.wait, command)
        except CommandNotStarted as error:
            print("cannot start %s: %s" % (command[0], error), file=sys.stderr)
            return EXIT_COMMAND_NOT_STARTED
        if status_code is None:
            print("busy: %s not free for %s; the command did not run" % (parsed.host, parsed.who), file=sys.stderr)
            return EXIT_BUSY
        return status_code
    if parsed.command == "acquire":
        lease = acquire_lease(LOCK_ROOT, parsed.who, parsed.host, parsed.lease, parsed.wait)
        if lease is None:
            print("busy: no Pi free for %s; ask again" % parsed.who, file=sys.stderr)
            return EXIT_BUSY
        print("%s %s" % lease)
    elif parsed.command == "release":
        held_by = release(LOCK_ROOT, parsed.host, parsed.who, parsed.token)
        if held_by is not None:
            print("refused: %s is held by %s, not by %s" % (parsed.host, held_by, parsed.who), file=sys.stderr)
            return EXIT_NOT_HOLDER
    elif parsed.command == "extend":
        if not extend(LOCK_ROOT, parsed.host, parsed.who, parsed.token, parsed.lease):
            holding = holder(LOCK_ROOT, parsed.host)
            print("refused: %s does not hold %s with this token and time left (%s)"
                  % (parsed.who, parsed.host, "held by %s" % holding if holding else "nobody holds it"),
                  file=sys.stderr)
            return EXIT_NOT_HOLDER
    else:
        print("\n".join(status(LOCK_ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

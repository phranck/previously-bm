#!/usr/bin/env python3
"""Answers the NeXTSTEP dialogs the test Pis are left in, with nobody at them.

A test Pi that a session leaves in a dialog, such as the Power panel that
the power key (F10) opens, sits in it until somebody answers it. Every
POLL_SECONDS this tool reads the structured Previous dialog state through
tests/pi/testloop.py. No Start Disk is recognized and recovered through
native HTTP without a screenshot. Every other dialog is told from a
screenshot by its entry in tests/pi/screens.json (tests/pi/screens.py). A
dialog that stays for STABLE_SECONDS is put to the answer ANSWERS names for
it, and a Pi that was just answered gets STABLE_SECONDS more before its next
answer. An answer that finds nothing to do returns False and writes no line.
A Pi that runs no test build is left alone, and a Pi that a session holds by
tests/pi/pilock.py is answered only after HELD_STABLE_SECONDS, since that
session normally answers its own dialogs. Each Pi is polled in a thread of
its own, so a Pi that does not answer, for which testloop.py tries again for
up to a minute, holds up only itself.

    dialogwatch.py [--log FILE]

Each answer is one line: the local time, the Pi, the dialog and the answer.
So is each change of a Pi between watched, not a test build, unreachable,
password refused and failed. A Pi that refuses the password is not asked
again, since its admin locks a source out that guesses wrong too often. The
lines go to the standard output, and with --log also to the end of FILE.
The tool runs until it is interrupted (Ctrl-C), and then exits with
EXIT_INTERRUPTED.

The admin's password comes from where tests/pi/testloop.py takes it
(testloop.admin_password()). Only Python's standard library is needed
(docs/adr/0008).
"""

import argparse
import datetime
import sys
import threading
import time

import pilock
import screens
import testloop

# The domain the router gives the test Pis' names: `.fritz.box`.
ROUTER_DOMAIN = ".fritz.box"
# The test Pis, by the names their router gives them: each of pilock.HOSTS
# with ROUTER_DOMAIN, such as `next4.fritz.box`.
HOSTS = tuple(name + ROUTER_DOMAIN for name in pilock.HOSTS)
# The least time between two looks at a Pi's screen, in seconds: `3`. A
# screenshot is 2.8 MB (testloop.py) and the Pi's admin serves one request at
# a time, so a Pi 4 that needs 8 to 48 seconds for a screenshot would be busy
# with the watcher alone at this pace. pause_after() stretches the time.
POLL_SECONDS = 3
# How many times as long as a poll took the watcher leaves a Pi alone before
# the next poll, so the Pi spends at most one seventh of its time on the watcher:
# `6`.
QUIET_FACTOR = 6
# The longest time the watcher leaves a Pi alone between two polls, in seconds,
# so a dialog is still answered within a few minutes: `120`.
MAX_POLL_SECONDS = 120
# How long a known dialog stays on the screen unchanged before it is
# answered, and how long a Pi waits after an answer before its next one, so
# a key that does not close the dialog is not sent again at every poll.
STABLE_SECONDS = 20
# How long a known dialog stays unchanged on the screen of a Pi that a session
# holds by tests/pi/pilock.py before it is answered. The holder normally
# answers its own dialogs, so this is longer than STABLE_SECONDS: the watcher
# steps in only when the holder has been idle for this long.
HELD_STABLE_SECONDS = 90
# The reason the admin gives a wrong password (kReasonPasswordRefused,
# interface/admin-frame/reasons.hpp).
REASON_PASSWORD_REFUSED = "password.refused"
# The reason discovery and structured state are switched off, while the
# existing screenshot and key routes remain available.
REASON_UTCP_UNAVAILABLE = "utcp.unavailable"
# The exit status after Ctrl-C: 128 plus SIGINT's number, as a shell reports
# a program that SIGINT ended.
EXIT_INTERRUPTED = 130
# The exit status when the admin password is not set.
EXIT_NO_PASSWORD = 1
# The kernel's log lines of a request to switch the NeXT off, as
# emulator/previous/machine/requests.cpp writes them: the request is made, and
# the NeXT did not carry it out within its wait (core/next/next_shutdown.hpp).
# testloop.SWITCHED_OFF is the line that follows a switch-off the NeXT made.
POWER_ASKED = "the NeXT is asked to switch itself off"
POWER_LAPSED = "the NeXT did not switch itself off in time"

# What a Pi is, as the log line of a change says it.
STATE_WATCHED = "watched"
STATE_NOT_TEST_BUILD = "not a test build, left alone"
# The start of the state of a Pi that a session holds by pilock.py; the
# session's name follows it.
STATE_HELD = "held by"
STATE_UNREACHABLE = "unreachable"
STATE_PASSWORD_REFUSED = "password refused, not asked again"
# The start of the state of a Pi whose poll raised any other error; the
# error's text follows it.
STATE_FAILED = "failed:"


def held_by(host):
    """The name of the session that holds HOST by pilock.py, or None if nobody
    does, or the lease ran out.

    A session that holds a test Pi does its own shutdowns and restarts, so the
    watcher answers nothing on it. HOST is a name as the tests give it, such
    as next4.fritz.box, and pilock.py names the Pi by its first label.
    """
    return pilock.holder(pilock.LOCK_ROOT, host)


def power_request_lapsed(log):
    """True if LOG's last power event is a request to switch the NeXT off that
    the NeXT did not carry out in time, so the Power panel waits unanswered.
    False while such a request still waits, after a switch-off the NeXT made
    following the request, and for a log without a request.

    LOG is the Pi's whole log as testloop.read_log() gives it.
    """
    last_lapsed = log.rfind(POWER_LAPSED)
    return last_lapsed > max(log.rfind(POWER_ASKED), log.rfind(testloop.SWITCHED_OFF))


def answer_power_panel(host):
    """Presses Return on HOST, which Turn It Off gives on the Power panel, if the
    Pi's log says the NeXT did not switch itself off in time after a request
    (power_request_lapsed()). The NeXT then switches itself off the way
    testloop.shutdown() makes it. A request that still waits is left to the
    NeXT, and without a request the panel is left open: no key this tool
    presses closes it, since Escape and Command-period do not (measured on
    November 2, 2026 on next4.fritz.box and next5.fritz.box).

    Returns True if Return was pressed.
    """
    if not power_request_lapsed(testloop.read_log(host)):
        return False
    testloop.key(host, testloop.USAGE_RETURN)
    return True


def answer_switched_off(host):
    """Presses Return on HOST, which Switch NeXT On gives on the Switched Off
    panel that Previously shows once the NeXT has switched itself off. The
    NeXT is switched on again, the state a test Pi is meant to be left in.

    Returns True, since the key is always pressed.
    """
    testloop.key(host, testloop.USAGE_RETURN)
    return True


# The one dialog name shared by the structured state, screens.json and ANSWERS.
NO_START_DISK = "no_start_disk"
# The three values Previous's dialog tracker reports for a missing start disk.
NO_START_DISK_VARIANTS = ("no_start_disk_scsi", "no_start_disk_optical", "no_start_disk_floppy")
# The native recovery route.
START_FROM_DISK_ROUTE = "/api/test/start-from-disk"


def no_start_disk_dialog(host):
    """Returns NO_START_DISK if HOST's structured state names a missing start
    disk, and None for every other dialog. Reads only the native JSON state
    (testloop.system_state()), without requesting a screenshot.
    """
    state = testloop.system_state(host)
    dialog = state.get("previous", {}).get("dialog")
    return NO_START_DISK if dialog in NO_START_DISK_VARIANTS else None


def answer_no_start_disk(host):
    """Queues the existing recovery image in the first SCSI target on HOST
    (testloop.native_action()). Returns True only when the native route
    accepts the request, never as a claim that NeXTSTEP reached the
    Workspace.
    """
    accepted, _ = testloop.native_action(host, START_FROM_DISK_ROUTE)
    return accepted


# Each dialog that is answered, by its structured or visual name, to the
# function that answers it on a host. The function's name is the answer's name
# in the log line, and it returns True if it answered.
ANSWERS = {
    "power_panel": answer_power_panel,
    "switched_off": answer_switched_off,
    NO_START_DISK: answer_no_start_disk,
}


def identify(ppm):
    """The name of a visual dialog the binary PPM PPM shows, or None.

    A dialog is one that ANSWERS and screens.json both name and screens.shows()
    recognizes, except No Start Disk, which belongs only to the structured
    state. screens.json is read at every call, so an entry added to it counts
    from the next poll on.
    """
    for name in screens.load_screens():
        if name in ANSWERS and name != NO_START_DISK and screens.shows(ppm, name):
            return name
    return None


def due(watch, dialog, now, stable_seconds=None):
    """Records that a Pi shows DIALOG at NOW and returns True if DIALOG is to
    be answered now.

    WATCH is the Pi's record, a dict that is empty at the start: "dialog" is
    the dialog last seen (None for none), "since" the time it was first seen
    without a break, and "answered" the time of the Pi's last answer. DIALOG
    is a name from no_start_disk_dialog(), identify() or None. NOW is a
    monotonic time in seconds. A dialog stays unchanged while the structured
    state or the visual comparison gives the same name. A dialog that goes
    away or is replaced starts the time again. The answer is due once the
    dialog has shown for STABLE_SECONDS, or for stable_seconds if given
    (watch_host() passes HELD_STABLE_SECONDS for a Pi a session holds), and
    the Pi's last answer lies at least as long back.
    """
    if stable_seconds is None:
        stable_seconds = STABLE_SECONDS
    if dialog != watch.get("dialog") or "since" not in watch:
        watch["dialog"] = dialog
        watch["since"] = now
    if dialog is None or now - watch["since"] < stable_seconds:
        return False
    if "answered" in watch and now - watch["answered"] < stable_seconds:
        return False
    watch["answered"] = now
    return True


def log_line(when, host, *words):
    """The log line for HOST at the local datetime WHEN: the time as ISO 8601
    to the second with its offset, HOST and WORDS, apart by spaces."""
    return " ".join((when.isoformat(timespec="seconds"), host) + words)


def watch_host(host, watch, now, write):
    """Polls HOST once at the monotonic time NOW and answers a dialog that is
    due (due() says when), with WATCH as HOST's record.

    A Pi that runs no test build is neither looked at nor pressed, and one
    that refused the password is not asked again. WRITE is given one log
    line for an answer and one for a change of HOST's state, which
    watch["state"] keeps. A Pi that does not answer is unreachable and any
    other error makes it failed; both start the time of the dialog again.
    """
    if watch.get("state") == STATE_PASSWORD_REFUSED:
        return
    try:
        holder = held_by(host)
        if not testloop.status(host).get("test_build"):
            state, dialog = STATE_NOT_TEST_BUILD, None
        else:
            state = STATE_WATCHED if holder is None else "%s %s" % (STATE_HELD, holder)
            try:
                dialog = no_start_disk_dialog(host)
            except testloop.Refused as refused:
                if refused.reason != REASON_UTCP_UNAVAILABLE:
                    raise
                dialog = None
            if dialog is None:
                dialog = identify(testloop.screenshot(host))
        stable_seconds = STABLE_SECONDS if holder is None else HELD_STABLE_SECONDS
        if due(watch, dialog, now, stable_seconds):
            answer = ANSWERS[dialog]
            if answer(host):
                write(log_line(datetime.datetime.now().astimezone(), host, dialog, answer.__name__))
    except testloop.NoAnswer:
        state = STATE_UNREACHABLE
        due(watch, None, now)
    except testloop.Refused as refused:
        state = (STATE_PASSWORD_REFUSED if refused.reason == REASON_PASSWORD_REFUSED
                 else "%s %s" % (STATE_FAILED, refused))
        due(watch, None, now)
    except Exception as error:  # noqa: BLE001 (any error is logged, and the next poll comes)
        state = "%s %s" % (STATE_FAILED, error)
        due(watch, None, now)
    if state != watch.get("state"):
        watch["state"] = state
        write(log_line(datetime.datetime.now().astimezone(), host, state))


def pause_after(poll_seconds):
    """The time in seconds to leave a Pi alone after a poll that took
    POLL_SECONDS: QUIET_FACTOR times as long, but at least the module's
    POLL_SECONDS and at most MAX_POLL_SECONDS."""
    return max(POLL_SECONDS, min(MAX_POLL_SECONDS, QUIET_FACTOR * poll_seconds))


def watch_forever(host, write, stopped):
    """Polls HOST with watch_host() until the event STOPPED is set, leaving
    it alone for pause_after() the time a poll took in between.

    Every request of a poll ends in time (testloop.exchange()), and
    watch_host() writes a poll that failed or timed out as the Pi's state. An
    error that still leaves a poll, such as a log line WRITE cannot write,
    goes to stderr, and the next poll comes all the same, so the thread of a
    Pi never ends before STOPPED."""
    watch = {}
    while not stopped.is_set():
        started = time.monotonic()
        try:
            watch_host(host, watch, started, write)
        except Exception as error:  # noqa: BLE001 (the loop outlives any error of one poll)
            print("dialogwatch: %s: %s" % (host, error), file=sys.stderr, flush=True)
        stopped.wait(pause_after(time.monotonic() - started))


def writer(log_path):
    """A function that prints a log line and, if LOG_PATH is not None, adds
    it to the end of the file at LOG_PATH at once. The Pis' threads share
    it, so it writes one line at a time."""
    lock = threading.Lock()

    def write(line):
        """Prints LINE, and adds it to the log file if there is one."""
        with lock:
            print(line, flush=True)
            if log_path is not None:
                with open(log_path, "a", encoding="utf-8") as log_file:
                    log_file.write(line + "\n")
    return write


def main(arguments):
    """Watches the test Pis until interrupted (see the module's docstring).
    Returns EXIT_NO_PASSWORD at once if the admin password is not set, and
    EXIT_INTERRUPTED after Ctrl-C, once every Pi's thread is told to stop."""
    parser = argparse.ArgumentParser(description="Answers the NeXTSTEP dialogs the test Pis are left in.")
    parser.add_argument("--log", metavar="FILE", help="also add each line to the end of FILE")
    options = parser.parse_args(arguments)
    try:
        testloop.admin_password()
    except testloop.TestLoopError as error:
        print("dialogwatch: %s" % error, file=sys.stderr)
        return EXIT_NO_PASSWORD
    write = writer(options.log)
    stopped = threading.Event()
    # Daemon threads, so a poll that waits for a Pi does not keep the tool
    # from exiting.
    threads = [threading.Thread(target=watch_forever, args=(host, write, stopped), name=host, daemon=True)
               for host in HOSTS]
    for thread in threads:
        thread.start()
    try:
        # The main thread only waits for Ctrl-C, in pauses that end, so that
        # Python sees the interrupt however it is delivered.
        while True:
            time.sleep(POLL_SECONDS)
    except KeyboardInterrupt:
        stopped.set()
    return EXIT_INTERRUPTED


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

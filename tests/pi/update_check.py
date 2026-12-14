#!/usr/bin/env python3
"""Checks the admin's update from GitHub's releases on a test Pi, with nobody at the Pi.

    update_check.py HOST KERNEL INSTALLED PUBLISHED --choice automatic|manual --who NAME

KERNEL is a test build that reports the version INSTALLED, older than the
release PUBLISHED, which GitHub lists for phranck/previously-bm (a prerelease
that scripts/build/release.py --prerelease publishes). The check deploys
KERNEL, keeps the choice with POST /api/updates and restarts the Pi, so the
start reads the choice from the card. With automatic it waits until GET
/api/update names PUBLISHED as newer without asking for a lookup, so the Pi
found it on its own; its first watch runs before the clock is set, so that can
take one watch more (AUTOMATIC_WAIT_SECONDS). With manual it checks that the
Pi's log has no lookup MANUAL_QUIET_SECONDS after the start, where a Pi set to
automatic has its first, then asks with POST /api/updates/look, Preferences'
Check Now. Then GET /api/update/notes?since=1 has to list PUBLISHED; the check
shuts NeXTSTEP down, installs PUBLISHED
with POST /api/update, and waits until the Pi has restarted into it by itself:
/api/update then names PUBLISHED as installed and nothing newer once Check Now
asked, and the Workspace shows. It prints how long the lookup, the install and the start took,
and keeps the choice to look on its own again, the card's default.

NAME and PILOCK_TOKEN have to hold HOST's lease (tests/pi/pilock.py).
"""

import json
import os
import subprocess
import sys
import time

import pilock
import testloop

# The admin's update: the installed release, the newest published one, whether it is newer, and the install's record.
UPDATE_ROUTE = "/api/update"
# Whether the Pi looks for a release on its own, read and kept; and Check Now.
UPDATES_ROUTE = "/api/updates"
LOOK_ROUTE = "/api/updates/look"
# The member of UPDATES_ROUTE's answers that holds the choice, and the one that says it was kept.
AUTOMATIC_MEMBER = "automatic"
# The choices --choice takes, and what each keeps as AUTOMATIC_MEMBER.
CHOICE_OPTION = "--choice"
CHOICES = {"automatic": True, "manual": False}
# How long after its start a Pi set to manual has to have logged no lookup: three times the 10 s after which a Pi set to
# automatic logs its first (00:00:09.76 on next5, 2026-12-10).
MANUAL_QUIET_SECONDS = 30
# The line every lookup logs (ReleaseUpdate::FetchList() in interface/admin-update/release_update.cpp).
LOOKUP_LOG_MARK = "admin: Release lookup:"
# The admin's time between two watches (kWatchEverySeconds in interface/admin-update/release_update.hpp).
WATCH_EVERY_SECONDS = 300
# The longest wait for a Pi set to automatic to name a release on its own: the first watch runs before the clock is
# set and finds nothing, so the second, one watch later, has LOOKUP_WAIT_SECONDS for its answer.
AUTOMATIC_WAIT_SECONDS = WATCH_EVERY_SECONDS + 60
# The lease pilock.py run gives the check, renewed as the check goes on, as a run takes longer than one lease.
PILOCK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pilock.py")
LEASE_MINUTES = "15"
# How often a wait that asks repeats Check Now: the admin's 20 s between two lookups (kLookupSoonestSeconds in
# interface/admin-update/release_update.hpp), so a lookup that ran before the clock was set is followed by one after.
LOOK_AGAIN_SECONDS = 20
# The notes of every release newer than the installed one, with the runs of releases that share them.
NOTES_SINCE_ROUTE = "/api/update/notes?since=1"
# The members of UPDATE_ROUTE's answer (interface/admin-update/update_routes.cpp).
INSTALLED_MEMBER = "installed"
PUBLISHED_MEMBER = "published"
NEWER_MEMBER = "newer"
PROGRESS_MEMBER = "progress"
# The members of NOTES_SINCE_ROUTE's answer: the runs, and each run's newest release.
VERSIONS_MEMBER = "versions"
LAST_MEMBER = "last"
# The members of an install's record (interface/admin-disks/job_record.cpp): whether it went through and why not.
OK_MEMBER = "ok"
FAILED_MEMBER = "failed"
REASON_MEMBER = "reason"
# The longest wait for GET /api/update to name a published release: three times the admin's 20 s between two lookups
# (kLookupSoonestSeconds in interface/admin-update/release_update.hpp), as the first lookup starts with the first ask.
LOOKUP_WAIT_SECONDS = 60
# The longest wait from POST /api/update to the Pi going away for its restart: the kernel of about 14 MB, its sums and
# signature downloaded through the Pi's TLS client, checked and written to the card.
INSTALL_WAIT_SECONDS = 600
# The usage line and the exit codes.
USAGE = "usage: update_check.py HOST KERNEL INSTALLED PUBLISHED --choice automatic|manual --who NAME"
EXIT_OK = 0
EXIT_FAILED = 1
EXIT_USAGE = 2
# How many arguments the check takes after the --choice and --who options are taken out.
ARGUMENT_COUNT = 4


class UpdateCheckError(testloop.TestLoopError):
    """The update did not do what the check expects."""


def take_choice(arguments):
    """ARGUMENTS without CHOICE_OPTION and its value, and what that value keeps as AUTOMATIC_MEMBER; None for the
    choice where the option is missing or names none of CHOICES."""
    if CHOICE_OPTION not in arguments:
        return arguments, None
    at = arguments.index(CHOICE_OPTION)
    value = arguments[at + 1] if at + 1 < len(arguments) else None
    return arguments[:at] + arguments[at + 2:], CHOICES.get(value)


def require_chosen(answer, automatic):
    """Raises UpdateCheckError unless ANSWER, POST UPDATES_ROUTE's or LOOK_ROUTE's, says ok and AUTOMATIC."""
    if answer.get(OK_MEMBER) is not True or answer.get(AUTOMATIC_MEMBER) is not automatic:
        raise UpdateCheckError("the choice answers %s, not ok with %s %s" % (answer, AUTOMATIC_MEMBER, automatic))


def choose(host, automatic):
    """Keeps on HOST whether it looks for a release on its own, and checks the answer."""
    body = json.dumps({AUTOMATIC_MEMBER: automatic}).encode()
    require_chosen(json.loads(testloop.request(host, UPDATES_ROUTE, body, "POST")), automatic)


def lookups_in(log):
    """The lines of LOG that tell a lookup."""
    return [line for line in log.splitlines() if LOOKUP_LOG_MARK in line]


def require_quiet(host):
    """Raises UpdateCheckError where HOST, set to manual, looked on its own: a lookup in its log since its start
    MANUAL_QUIET_SECONDS after it, or a published release named."""
    time.sleep(MANUAL_QUIET_SECONDS)
    looked = lookups_in(testloop.log_since_start(host))
    answer = update(host) or {}
    if looked or answer.get(PUBLISHED_MEMBER) is not None:
        raise UpdateCheckError("%s, set to manual, looked on its own: %s %s" % (host, looked, answer))


def extend_lease(host, who):
    """Gives WHO's lease of HOST LEASE_MINUTES more from now, with the token pilock.py run passed in PILOCK_TOKEN."""
    token = os.environ.get("PILOCK_TOKEN", "")
    slot = pilock.pi_name(testloop.split_port(host)[0])
    if slot is None:
        raise UpdateCheckError("%s names no test Pi" % host)
    renewed = subprocess.run([sys.executable, PILOCK, "extend", slot, "--who", who, "--token", token, "--lease", LEASE_MINUTES],
                             capture_output=True, text=True, check=False)
    if renewed.returncode != 0:
        raise UpdateCheckError("the lease of %s could not be extended: %s" % (host, renewed.stderr.strip()))


def look(host, automatic):
    """Asks HOST for a lookup with LOOK_ROUTE, Check Now, and checks its answer."""
    require_chosen(json.loads(testloop.request(host, LOOK_ROUTE, b"", "POST")), automatic)


def update(host):
    """HOST's GET UPDATE_ROUTE as a dict, from a single attempt, or None where it gets no answer."""
    try:
        return json.loads(testloop.request(host, UPDATE_ROUTE, repeatable=False))
    except testloop.NoAnswer:
        return None


def failure(record):
    """The told reason of the install's RECORD where it failed, else None."""
    if not isinstance(record, dict) or record.get(OK_MEMBER) is not False:
        return None
    failed = record.get(FAILED_MEMBER)
    return failed.get(REASON_MEMBER) if isinstance(failed, dict) else str(failed)


def require_answer(answer, installed, published, newer):
    """Raises UpdateCheckError unless ANSWER, GET UPDATE_ROUTE's, names INSTALLED, PUBLISHED and NEWER."""
    expected = {INSTALLED_MEMBER: installed, PUBLISHED_MEMBER: published, NEWER_MEMBER: newer}
    seen = {member: answer.get(member) for member in expected}
    if seen != expected:
        raise UpdateCheckError("%s answers %s, not %s" % (UPDATE_ROUTE, seen, expected))


def newest_in_notes(answer):
    """The newest release NOTES_SINCE_ROUTE's ANSWER lists, or None where it lists none."""
    runs = answer.get(VERSIONS_MEMBER) or []
    return runs[0].get(LAST_MEMBER) if runs and isinstance(runs[0], dict) else None


def wait_for_published(host, published, seconds=LOOKUP_WAIT_SECONDS, asking=None):
    """Asks HOST's GET UPDATE_ROUTE every STATUS_POLL_SECONDS until it names a published release, and returns that
    answer. With ASKING, the choice HOST keeps, it asks for a lookup with Check Now every LOOK_AGAIN_SECONDS meanwhile;
    without, HOST has to look on its own. Raises UpdateCheckError where none is named within SECONDS,
    LOOKUP_WAIT_SECONDS by default."""
    deadline = time.monotonic() + seconds
    looked_at = None
    while time.monotonic() < deadline:
        if asking is not None and (looked_at is None or time.monotonic() - looked_at >= LOOK_AGAIN_SECONDS):
            look(host, asking)
            looked_at = time.monotonic()
        answer = update(host)
        if answer is not None and answer.get(PUBLISHED_MEMBER) is not None:
            return answer
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise UpdateCheckError("%s named no published release within %d s (%s expected)" % (host, seconds, published))


def wait_for_install(host):
    """Asks HOST's GET UPDATE_ROUTE every STATUS_POLL_SECONDS until HOST stops answering for its restart, and
    returns the last install record it answered. Raises UpdateCheckError where the record says the install failed,
    or HOST still answers after INSTALL_WAIT_SECONDS."""
    deadline = time.monotonic() + INSTALL_WAIT_SECONDS
    record = None
    while time.monotonic() < deadline:
        answer = update(host)
        if answer is None:
            return record
        record = answer.get(PROGRESS_MEMBER)
        reason = failure(record)
        if reason is not None:
            raise UpdateCheckError("the install on %s failed: %s (%s)" % (host, reason, json.dumps(record)))
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise UpdateCheckError("%s still answered %d s after the install started (%s)"
                           % (host, INSTALL_WAIT_SECONDS, json.dumps(record)))


def check(host, who, kernel, installed, published, automatic):
    """Runs the check (see the module's docstring) on HOST, under WHO's lease, and prints its times."""
    testloop.deploy(host, kernel)
    testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
    choose(host, automatic)
    extend_lease(host, who)
    restarted = time.monotonic()
    testloop.restart(host)
    if automatic:
        asked = restarted
        require_answer(wait_for_published(host, published, AUTOMATIC_WAIT_SECONDS), installed, published, True)
    else:
        require_quiet(host)
        asked = time.monotonic()
        require_answer(wait_for_published(host, published, asking=automatic), installed, published, True)
    looked = time.monotonic()
    notes = json.loads(testloop.request(host, NOTES_SINCE_ROUTE))
    if newest_in_notes(notes) != published:
        raise UpdateCheckError("%s lists %s, not %s" % (NOTES_SINCE_ROUTE, newest_in_notes(notes), published))
    testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
    extend_lease(host, who)
    testloop.shutdown(host)
    boot_before = testloop.status(host).get("boot")
    started = time.monotonic()
    testloop.request(host, UPDATE_ROUTE, b"", "POST", repeatable=False)
    record = wait_for_install(host)
    gone = time.monotonic()
    after = testloop.wait_for_new_boot(host, boot_before)
    back = time.monotonic()
    testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
    shown = time.monotonic()
    require_answer(wait_for_published(host, published, asking=automatic), published, published, False)
    choose(host, True)
    print("%s (%s): lookup %.1f s (from the restart for automatic, from the first Check Now for manual), install until the restart %.1f s (last record %s), restart until the admin answers "
          "%.1f s, until the Workspace %.1f s; runs %s, test build %s"
          % (host, "automatic" if automatic else "manual", looked - asked, gone - started, json.dumps(record), back - gone, shown - gone, after.get("commit"),
             after.get("test_build")))


def main(arguments):
    """Runs the check for the arguments (see the module's docstring) and returns the exit code."""
    arguments, who = testloop.take_who(arguments)
    arguments, automatic = take_choice(arguments)
    if len(arguments) != ARGUMENT_COUNT or automatic is None:
        print(USAGE, file=sys.stderr)
        return EXIT_USAGE
    host, kernel, installed, published = arguments
    try:
        testloop.require_lease(host, who)
        testloop.LEASES[host] = who
        check(host, who, kernel, installed, published, automatic)
    except testloop.NoLease as refusal:
        print("update_check: %s" % refusal, file=sys.stderr)
        return refusal.exit_code
    except testloop.TestLoopError as error:
        print("update_check: %s" % error, file=sys.stderr)
        return EXIT_FAILED
    finally:
        testloop.LEASES.pop(host, None)
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

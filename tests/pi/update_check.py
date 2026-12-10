#!/usr/bin/env python3
"""Checks the admin's update from GitHub's releases on a test Pi, with nobody at the Pi.

    update_check.py HOST KERNEL INSTALLED PUBLISHED --who NAME

KERNEL is a test build that reports the version INSTALLED, older than the
release PUBLISHED, which GitHub lists for phranck/previously-bm (a prerelease
that scripts/build/release.py --prerelease publishes). The check deploys
KERNEL, waits until GET /api/update names PUBLISHED as newer and GET
/api/update/notes?since=1 lists it, shuts NeXTSTEP down, installs PUBLISHED
with POST /api/update, and waits until the Pi has restarted into it by itself:
/api/update then names PUBLISHED as installed and nothing newer, and the
Workspace shows. It prints how long the lookup, the install and the start took.

NAME and PILOCK_TOKEN have to hold HOST's lease (tests/pi/pilock.py).
"""

import json
import sys
import time

import testloop

# The admin's update: the installed release, the newest published one, whether it is newer, and the install's record.
UPDATE_ROUTE = "/api/update"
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
USAGE = "usage: update_check.py HOST KERNEL INSTALLED PUBLISHED --who NAME"
EXIT_OK = 0
EXIT_FAILED = 1
EXIT_USAGE = 2
# How many arguments the check takes after the --who option is taken out.
ARGUMENT_COUNT = 4


class UpdateCheckError(testloop.TestLoopError):
    """The update did not do what the check expects."""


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


def wait_for_published(host, published):
    """Asks HOST's GET UPDATE_ROUTE every STATUS_POLL_SECONDS until it names a published release, and returns that
    answer. Raises UpdateCheckError where none is named within LOOKUP_WAIT_SECONDS, or another than PUBLISHED."""
    deadline = time.monotonic() + LOOKUP_WAIT_SECONDS
    while time.monotonic() < deadline:
        answer = update(host)
        if answer is not None and answer.get(PUBLISHED_MEMBER) is not None:
            return answer
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise UpdateCheckError("%s named no published release within %d s (%s expected)"
                           % (host, LOOKUP_WAIT_SECONDS, published))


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


def check(host, kernel, installed, published):
    """Runs the check (see the module's docstring) on HOST and prints its times."""
    testloop.deploy(host, kernel)
    testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
    asked = time.monotonic()
    require_answer(wait_for_published(host, published), installed, published, True)
    looked = time.monotonic()
    notes = json.loads(testloop.request(host, NOTES_SINCE_ROUTE))
    if newest_in_notes(notes) != published:
        raise UpdateCheckError("%s lists %s, not %s" % (NOTES_SINCE_ROUTE, newest_in_notes(notes), published))
    testloop.shutdown(host)
    boot_before = testloop.status(host).get("boot")
    started = time.monotonic()
    testloop.request(host, UPDATE_ROUTE, b"", "POST", repeatable=False)
    record = wait_for_install(host)
    gone = time.monotonic()
    after = testloop.wait_for_new_boot(host, boot_before)
    back = time.monotonic()
    require_answer(update(host) or {}, published, published, False)
    testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
    shown = time.monotonic()
    print("%s: lookup %.1f s, install until the restart %.1f s (last record %s), restart until the admin answers "
          "%.1f s, until the Workspace %.1f s; runs %s, test build %s"
          % (host, looked - asked, gone - started, json.dumps(record), back - gone, shown - gone, after.get("commit"),
             after.get("test_build")))


def main(arguments):
    """Runs the check for the arguments (see the module's docstring) and returns the exit code."""
    arguments, who = testloop.take_who(arguments)
    if len(arguments) != ARGUMENT_COUNT:
        print(USAGE, file=sys.stderr)
        return EXIT_USAGE
    host, kernel, installed, published = arguments
    try:
        testloop.require_lease(host, who)
        testloop.LEASES[host] = who
        check(host, kernel, installed, published)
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

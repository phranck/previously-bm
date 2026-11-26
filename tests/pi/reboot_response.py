#!/usr/bin/env python3
"""Checks the Pi's answer to POST /api/pi/reboot on a leased test Pi.

Usage: python3 tests/pi/reboot_response.py HOST RUN_DIR

HOST is one of the test Pis tests/pi/pilock.py leases (pilock.HOSTS).

The whole answer must reach the client before the Pi resets. The client reads
the answer to its end and closes the connection, and only then does the Pi's
server act on it (Server::Linger() in interface/admin-frame/server.cpp). After
the new boot, the Pi's log must show, between the request and the next boot,
the server's line that the client took the answer and closed its end
(kPowerAfterCloseLine in interface/admin-frame/server.hpp) before the kernel's
"Rebooting" line, which the kernel writes out just before the reset
(Kernel::Reboot() in boards/raspberry-pi/kernel/pi_kernel.cpp). The client's
close causes the server's line, so the two sides join without comparing the
Mac's clock with the Pi's. RUN_DIR/timeline.json holds the client's order and
the Pi's lines, and response_before_reboot is true only where that order was
seen. The test also confirms the Workspace and compares every admin-accessible
original file byte for byte. The admin's password comes from
testloop.admin_password(), never from this file.
"""

import hashlib
import json
import os
import re
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pilock  # noqa: E402
import testloop  # noqa: E402

WHO = "issue134-pi-reboot"
REBOOT_ROUTE = "/api/pi/reboot"
FILE_UNAVAILABLE = "file.unavailable"
# The header that defines the server's lines as it acts on a power request,
# relative to the repository's root.
SERVER_HEADER = os.path.join("interface", "admin-frame", "server.hpp")
# The server's line once the client took the whole answer and closed its end:
# the only one that proves the answer came before the reset.
CLOSED_CONSTANT = "kPowerAfterCloseLine"
# The server's line once the client kept its end open past kPowerPeerSeconds.
KEPT_OPEN_CONSTANT = "kPowerAfterWaitLine"
# The server's line once the client failed before the whole answer was out.
FAILED_CONSTANT = "kPowerWithoutAnswerLine"
# Every line the server writes as it acts on a power request, one per request.
CAUSE_CONSTANTS = (CLOSED_CONSTANT, KEPT_OPEN_CONSTANT, FAILED_CONSTANT)
# Ends the source of a line in Circle's log ("[TIME ]SOURCE: MESSAGE",
# CLogger::WriteV() in Circle's lib/logger.cpp); the time holds no such pair.
SOURCE_END = ": "
# The source of the admin's lines (kAdminLogSource in
# boards/raspberry-pi/admin/log_source.hpp).
ADMIN_SOURCE = "admin"
# The source of the kernel's lines (kKernelLogSource in
# boards/raspberry-pi/kernel/log_source.hpp).
KERNEL_SOURCE = "prvsly"
# The source of Circle's first line of a boot.
START_SOURCE = "logger"
# The kernel's last line before the reset, written out with the rest of the log
# before reboot() (Kernel::Reboot()).
RESET_MESSAGE = "Rebooting"
# How Circle's first line of a boot begins: "Circle VERSION started on MACHINE".
START_PREFIX = "Circle "
# What Circle's first line of a boot holds after the version.
START_MARK = " started on "
# What the admin's line for a POST to a route holds around the route: the address
# before it, the status and reason after it (WriteLogLine() in
# interface/admin-frame/request_log.cpp). request_mark() fills in the route.
REQUEST_MARK_FORMAT = " POST %s "
FILE_SPECS = (
    ("settings", "previously.cfg"),
    ("emulator-config", "previous.cfg"),
    ("saved-machines", "previously-machines.json"),
    ("wifi", "wpa_supplicant.conf"),
    ("dimension-rom", "ND_step1_v43.BIN"),
)


class Failure(Exception):
    """A controlled failure whose message contains no credential values."""


def accepted_reboot(body):
    """Whether BODY is a successful immediate-reboot answer."""
    try:
        answer = json.loads(body)
    except (ValueError, TypeError):
        return False
    return (
        answer.get("ok") is True
        and answer.get("reason") == "board.on-its-way"
        and answer.get("action") == "reboot"
        and answer.get("running") is True
    )


def server_lines(root=testloop.ROOT):
    """The server's lines as it acts on a power request, each constant of
    CAUSE_CONSTANTS mapped to its text, as SERVER_HEADER under ROOT defines
    them. Raises Failure where the header does not define one."""
    with open(os.path.join(root, SERVER_HEADER), encoding="utf-8") as header:
        text = header.read()
    lines = {}
    for name in CAUSE_CONSTANTS:
        found = re.search(r"\b%s = \"([^\"\\]*)\"" % name, text)
        if found is None:
            raise Failure("%s does not define %s" % (SERVER_HEADER, name))
        lines[name] = found.group(1)
    return lines


def message(line, source):
    """The message of LINE, a line of Circle's log, if SOURCE wrote it, or
    None: the source is the last word before the first SOURCE_END."""
    head, found, text = line.rstrip().partition(SOURCE_END)
    if not found or head.rsplit(" ", 1)[-1] != source:
        return None
    return text


def is_start(line):
    """Whether LINE is Circle's first line of a boot."""
    text = message(line, START_SOURCE)
    return text is not None and text.startswith(START_PREFIX) and START_MARK in text


def request_mark(route):
    """What the admin's line for a POST to ROUTE holds (REQUEST_MARK_FORMAT)."""
    return REQUEST_MARK_FORMAT % route


def reset_timeline(log, causes, route=REBOOT_ROUTE, last_message=RESET_MESSAGE):
    """The order of the last POST to ROUTE in LOG, the Pi's whole log, and of
    the reset or switching off it led to, which the kernel's LAST_MESSAGE
    announces. ROUTE is REBOOT_ROUTE and LAST_MESSAGE RESET_MESSAGE by
    default; the power-off check (check_poweroff() in checks.py) names its
    route and the kernel's line before it switches the Pi off.

    The segment runs from the last admin line for ROUTE (request_mark()) before
    the log's last boot to the first boot after it. CAUSES maps
    CAUSE_CONSTANTS to their texts (server_lines()). Returns a dict:
    "request", "cause", "reset" and "start" hold the line for each, "reset"
    the kernel's LAST_MESSAGE, or None where the segment has none, "segment"
    the segment's lines, and "response_before_reset" is True only where the
    segment's first cause line is the one for CLOSED_CONSTANT and comes before
    LAST_MESSAGE."""
    mark = request_mark(route)
    lines = log.splitlines()
    starts = [index for index, line in enumerate(lines) if is_start(line)]
    requests = [index for index, line in enumerate(lines)
                if mark in (message(line, ADMIN_SOURCE) or "")
                and starts and index < starts[-1]]
    timeline = {"request": None, "cause": None, "reset": None, "start": None, "segment": [],
                "response_before_reset": False}
    if not requests:
        return timeline
    request = requests[-1]
    start = next(index for index in starts if index > request)
    segment = range(request + 1, start)
    cause_texts = set(causes.values())
    cause = next((index for index in segment if message(lines[index], ADMIN_SOURCE) in cause_texts), None)
    reset = next((index for index in segment if message(lines[index], KERNEL_SOURCE) == last_message), None)
    timeline.update({
        "request": lines[request],
        "cause": None if cause is None else lines[cause],
        "reset": None if reset is None else lines[reset],
        "start": lines[start],
        "segment": lines[request:start + 1],
        "response_before_reset": (cause is not None and reset is not None and cause < reset
                                  and message(lines[cause], ADMIN_SOURCE) == causes[CLOSED_CONSTANT]),
    })
    return timeline


def save_bytes(run_dir, relative, data):
    path = os.path.join(run_dir, relative)
    descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(descriptor, "wb") as output:
        output.write(data)


def save_json(run_dir, relative, value):
    save_bytes(run_dir, relative,
               (json.dumps(value, indent=2, sort_keys=True) + "\n").encode("utf-8"))


def download_originals(host, run_dir):
    originals = {}
    os.mkdir(os.path.join(run_dir, "original"), 0o700)
    for entry, name in FILE_SPECS:
        try:
            data = testloop.request(host, "/api/file/" + entry)
            present = True
        except testloop.Refused as refused:
            if refused.reason != FILE_UNAVAILABLE:
                raise
            data, present = None, False
        originals[entry] = {"name": name, "data": data, "present": present}
        if present:
            save_bytes(run_dir, os.path.join("original", name), data)
    return originals


def verify_original_files(host, originals, run_dir):
    report = []
    for entry, record in originals.items():
        try:
            current = testloop.request(host, "/api/file/" + entry)
            present = True
        except testloop.Refused as refused:
            if refused.reason != FILE_UNAVAILABLE:
                raise
            current, present = None, False
        matches = present == record["present"] and (not present or current == record["data"])
        report.append({
            "file": record["name"],
            "expected_present": record["present"],
            "present": present,
            "matches_original": matches,
            "sha256": hashlib.sha256(current).hexdigest() if present else None,
        })
    save_json(run_dir, "configuration-verification.json", report)
    return all(item["matches_original"] for item in report)


def restore_original_files(host, originals):
    for entry, record in originals.items():
        if record["present"]:
            testloop.request(host, "/api/file/" + entry, record["data"], "POST", repeatable=True)


def wait_for_new_boot(host, boot_before, run_dir):
    """The status of HOST once it names a boot other than BOOT_BEFORE
    (testloop.wait_for_new_boot()), kept in RUN_DIR as status-after.json.
    Raises Failure where it does not come back in time, or comes back into a
    release build."""
    try:
        after = testloop.wait_for_new_boot(host, boot_before)
    except testloop.TestLoopError as error:
        raise Failure("the Pi did not restart within the allotted time") from error
    if after.get("test_build") is not True:
        raise Failure("the Pi restarted into a release build")
    save_json(run_dir, "status-after.json", after)
    return after


def preflight(host, run_dir):
    status = testloop.status(host)
    if status.get("test_build") is not True:
        raise Failure("the Pi does not run a test build")
    state = testloop.system_state(host)
    previous = state.get("previous", {})
    if (previous.get("running") is not True or previous.get("ready") is not True
            or previous.get("dialog") != "none"):
        raise Failure("the Pi does not show its original Workspace")
    save_json(run_dir, "status-before.json", status)
    save_json(run_dir, "system-state-before.json", state)
    save_bytes(run_dir, "before.ppm", testloop.screenshot(host))
    return status["boot"]


def safe_error(error):
    if isinstance(error, Failure):
        return str(error)
    if isinstance(error, testloop.Refused):
        return "an admin request was refused with reason " + (error.reason or "unnamed")
    return type(error).__name__


def release(host, token):
    holder = pilock.release(pilock.LOCK_ROOT, host, WHO, token)
    if holder is not None:
        raise Failure("the lease release was refused")
    testloop.LEASES.pop(host, None)
    if os.environ.get(pilock.TOKEN_VARIABLE) == token:
        os.environ.pop(pilock.TOKEN_VARIABLE, None)


def main(arguments):
    if len(arguments) != 2 or arguments[0] not in pilock.HOSTS:
        print(__doc__.strip())
        return 2
    host, run_dir = arguments
    run_dir = os.path.abspath(run_dir)
    if os.path.lexists(run_dir) and (
            not os.path.isdir(run_dir) or os.path.islink(run_dir) or os.listdir(run_dir)):
        print("RUN_DIR must be new or empty", file=sys.stderr)
        return 2
    os.makedirs(run_dir, mode=0o700, exist_ok=True)
    os.chmod(run_dir, 0o700)
    token = None
    reboot_started = False
    timeline = None
    try:
        causes = server_lines()
        lease = pilock.acquire_lease(pilock.LOCK_ROOT, WHO, host, 15.0, 120.0)
        if lease is None:
            raise Failure("the requested Pi was not free within the lease wait")
        acquired_host, token = lease
        if acquired_host != host:
            raise Failure("pilock returned a different host")
        os.environ[pilock.TOKEN_VARIABLE] = token
        testloop.LEASES[host] = WHO
        boot_before = preflight(host, run_dir)
        originals = download_originals(host, run_dir)
        reboot_started = True
        sent = time.monotonic()
        # request() returns once it has read the answer to its end and closed the connection.
        body = testloop.request(host, REBOOT_ROUTE, b"", "POST")
        answered = time.monotonic()
        save_bytes(run_dir, "reboot-response.json", body)
        if not accepted_reboot(body):
            raise Failure("the restart answer did not reach the client in the expected form")
        after = wait_for_new_boot(host, boot_before, run_dir)
        booted = time.monotonic()
        timeline = reset_timeline(testloop.read_log(host), causes)
        timeline["client_seconds_after_request"] = {
            "answer_read_and_closed": answered - sent,
            "new_boot_seen": booted - sent,
        }
        timeline["answer_bytes"] = len(body)
        save_json(run_dir, "timeline.json", timeline)
        if not timeline["response_before_reset"]:
            raise Failure("the Pi's log does not show that the client took the whole answer before the reset")
        save_bytes(run_dir, "after.ppm",
                   testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS))
        state = testloop.system_state(host)
        save_json(run_dir, "system-state-after.json", state)
        if not verify_original_files(host, originals, run_dir):
            raise Failure("an original file changed during the restart")
        report = {
            "host": host,
            "response_before_reboot": timeline["response_before_reset"],
            "boot_before": boot_before,
            "boot_after": after["boot"],
            "original_files_match": True,
            "run_dir": run_dir,
            "lease_released": True,
        }
    except BaseException as error:
        report = {
            "host": host,
            "error": safe_error(error),
            "run_dir": run_dir,
            "lease_released": False,
        }
        if timeline is not None:
            report["response_before_reboot"] = timeline["response_before_reset"]
        if reboot_started:
            try:
                restore_original_files(host, originals)
                workspace = testloop.wait_for_screen(
                    host, "workspace", testloop.WORKSPACE_WAIT_SECONDS)
                save_bytes(run_dir, "recovery-workspace.ppm", workspace)
                if not verify_original_files(host, originals, run_dir):
                    raise Failure("the recovery did not restore every original file")
                report["recovery"] = "Workspace and original files restored"
            except BaseException as recovery_error:
                report["recovery"] = "failed: " + safe_error(recovery_error)
                report["lease_holder"] = WHO
                save_json(run_dir, "result.json", report)
                print(json.dumps(report, sort_keys=True), flush=True)
                return 1
        if token is not None:
            release(host, token)
        report["lease_released"] = token is not None
        save_json(run_dir, "result.json", report)
        print(json.dumps(report, sort_keys=True), flush=True)
        return 1
    if token is not None:
        release(host, token)
    save_json(run_dir, "result.json", report)
    print(json.dumps(report, sort_keys=True), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

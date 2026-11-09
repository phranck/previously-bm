#!/usr/bin/env python3
"""Checks the Pi's answer to POST /api/pi/reboot on a leased test Pi.

Usage: python3 tests/pi/reboot_response.py next4|next5 RUN_DIR

The response must reach the client before the Pi starts another boot. The test
also confirms the Workspace and compares every admin-accessible original file
byte for byte. Credentials come from testloop's PRVSLY_ADMIN_PASSWORD_FILE or
PRVSLY_ADMIN_PASSWORD, never from this file.
"""

import hashlib
import json
import os
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pilock  # noqa: E402
import testloop  # noqa: E402

WHO = "issue134-pi-reboot"
REBOOT_ROUTE = "/api/pi/reboot"
SYSTEM_STATE_ROUTE = "/api/test/system-state"
FILE_UNAVAILABLE = "file.unavailable"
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


def wait_for_new_boot(host, boot_before, response_received, run_dir):
    deadline = time.monotonic() + testloop.RESTART_WAIT_SECONDS
    while time.monotonic() < deadline:
        try:
            after = testloop.status(host)
        except testloop.TestLoopError:
            after = None
        if after is not None and after.get("boot") not in (None, boot_before):
            if after.get("test_build") is not True:
                raise Failure("the Pi restarted into a release build")
            save_json(run_dir, "status-after.json", after)
            return after
        time.sleep(testloop.POLL_SECONDS)
    raise Failure("the Pi did not restart within the allotted time")


def preflight(host, run_dir):
    status = testloop.status(host)
    if status.get("test_build") is not True:
        raise Failure("the Pi does not run a test build")
    state = json.loads(testloop.request(host, SYSTEM_STATE_ROUTE))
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
    if len(arguments) != 2 or arguments[0] not in ("next4", "next5"):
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
    try:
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
        body = testloop.request(host, REBOOT_ROUTE, b"", "POST")
        save_bytes(run_dir, "reboot-response.json", body)
        if not accepted_reboot(body):
            raise Failure("the restart answer did not reach the client in the expected form")
        response_received = time.monotonic()
        after = wait_for_new_boot(host, boot_before, response_received, run_dir)
        if after["boot"] == boot_before:
            raise Failure("the Pi did not report another boot")
        save_bytes(run_dir, "after.ppm",
                   testloop.wait_for_screen(host, "workspace", testloop.WORKSPACE_WAIT_SECONDS))
        state = json.loads(testloop.request(host, SYSTEM_STATE_ROUTE))
        save_json(run_dir, "system-state-after.json", state)
        if not verify_original_files(host, originals, run_dir):
            raise Failure("an original file changed during the restart")
        report = {
            "host": host,
            "response_before_reboot": True,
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

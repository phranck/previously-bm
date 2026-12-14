#!/usr/bin/env python3
"""Tests of reboot_response: the answer it accepts, the order it reads from the
Pi's log, and the result main() writes from that order."""

import contextlib
import io
import json
import os
import tempfile
import unittest
from unittest import mock

import pilock
import reboot_response
import testloop

# The answer the Pi gives to an accepted reboot request.
ACCEPTED_BODY = b'{"ok":true,"reason":"board.on-its-way","action":"reboot","running":true}'
# The host the fake Pi answers as.
HOST = "next4"
# The boot the fake Pi reports before the reboot.
BOOT_BEFORE = "boot-before"
# The boot the fake Pi reports once the reboot request was answered.
BOOT_AFTER = "boot-after"
# The bytes every file of the fake Pi holds.
FILE_BYTES = b"original"
# The token the fake lease hands out.
LEASE_TOKEN = "token"
# The structured state of a Pi that shows its Workspace.
WORKSPACE_STATE = {"previous": {"running": True, "ready": True, "dialog": "none"}}
# The server's lines as interface/admin-frame/server.hpp defines them.
CAUSES = reboot_response.server_lines()


def line(source, text):
    """A line of Circle's log, as CLogger::WriteV() writes it with a timer."""
    return "00:00:41.20 %s: %s" % (source, text)


# The admin's line for the reboot request.
REQUEST = line("admin", "192.0.2.1 POST /api/pi/reboot 200 board.on-its-way")
# The admin's line for an unrelated request between the reboot request and the reset.
STATUS = line("admin", "192.0.2.1 GET /api/status 200")
# The kernel's last line before the reset.
RESET = line("prvsly", "Rebooting")
# Circle's first line of a boot.
START = line("logger", "Circle 50.0.1 started on Raspberry Pi 4 Model B 4GB")
# The server's line once the client took the whole answer and closed its end.
CLOSED = line("admin", CAUSES[reboot_response.CLOSED_CONSTANT])
# The server's line once the client kept its end open.
KEPT_OPEN = line("admin", CAUSES[reboot_response.KEPT_OPEN_CONSTANT])
# The server's line once the client failed before the whole answer was out.
FAILED = line("admin", CAUSES[reboot_response.FAILED_CONSTANT])
# The log of a reboot whose answer reached the client before the reset.
IN_ORDER = [START, REQUEST, STATUS, CLOSED, RESET, START]
# The log of a reboot whose answer the client completed only after the reset.
CLOSED_AFTER_RESET = [START, REQUEST, RESET, CLOSED, START]
# The route the poweroff check names, and the kernel's line before it switches the Pi off (check_poweroff() in
# checks.py, Kernel::PowerOff() in boards/raspberry-pi/kernel/pi_kernel.cpp).
POWER_OFF_ROUTE = "/api/pi/poweroff"
POWERING_OFF = "Powering off"


def timeline(lines, route=reboot_response.REBOOT_ROUTE, last_message=reboot_response.RESET_MESSAGE):
    """reset_timeline() over the log of LINES for ROUTE and LAST_MESSAGE, by default the reboot's."""
    return reboot_response.reset_timeline("\n".join(lines) + "\n", CAUSES, route, last_message)


class AcceptedRebootTest(unittest.TestCase):
    """The answers accepted_reboot() takes for an immediate reboot."""

    def test_the_successful_immediate_reboot_answer(self):
        self.assertTrue(reboot_response.accepted_reboot(ACCEPTED_BODY))

    def test_another_action_reason_or_state_is_not_accepted(self):
        for body in (
            b'{"ok":false,"reason":"board.on-its-way","action":"reboot","running":true}',
            b'{"ok":true,"reason":"guest.still-shutting-down","action":"reboot","running":true}',
            b'{"ok":true,"reason":"board.on-its-way","action":"poweroff","running":true}',
            b'{"ok":true,"reason":"board.on-its-way","action":"reboot","running":false}',
            b'not json',
        ):
            with self.subTest(body=body):
                self.assertFalse(reboot_response.accepted_reboot(body))


class ServerLinesTest(unittest.TestCase):
    """The server's lines, read from interface/admin-frame/server.hpp."""

    def test_every_cause_line_is_read_from_the_server_header(self):
        self.assertEqual(set(CAUSES), set(reboot_response.CAUSE_CONSTANTS))
        self.assertEqual(len(set(CAUSES.values())), len(CAUSES))
        self.assertTrue(all(CAUSES.values()))

    def test_a_header_without_a_line_fails(self):
        with tempfile.TemporaryDirectory() as root:
            os.makedirs(os.path.join(root, os.path.dirname(reboot_response.SERVER_HEADER)))
            with open(os.path.join(root, reboot_response.SERVER_HEADER), "w", encoding="utf-8") as header:
                header.write('inline constexpr std::string_view kPowerAfterCloseLine = "closed";\n')
            with self.assertRaises(reboot_response.Failure):
                reboot_response.server_lines(root)


class ResetTimelineTest(unittest.TestCase):
    """The order reset_timeline() reads from the Pi's log."""

    def test_the_close_before_the_reset_proves_the_answer_came_first(self):
        result = timeline(IN_ORDER)
        self.assertTrue(result["response_before_reset"])
        self.assertEqual((result["request"], result["cause"], result["reset"], result["start"]),
                         (REQUEST, CLOSED, RESET, START))
        self.assertEqual(result["segment"], IN_ORDER[1:])

    def test_an_answer_completed_after_the_reset_proves_nothing(self):
        result = timeline(CLOSED_AFTER_RESET)
        self.assertFalse(result["response_before_reset"])

    def test_a_client_that_kept_its_end_open_or_failed_proves_nothing(self):
        for cause in (KEPT_OPEN, FAILED):
            with self.subTest(cause=cause):
                result = timeline([START, REQUEST, cause, RESET, START])
                self.assertFalse(result["response_before_reset"])
                self.assertEqual(result["cause"], cause)

    def test_a_missing_line_proves_nothing(self):
        for lines in (
            [START, CLOSED, RESET, START],
            [START, REQUEST, CLOSED, START],
            [START, REQUEST, RESET, START],
            [START, REQUEST, CLOSED, RESET],
            [],
        ):
            with self.subTest(lines=lines):
                self.assertFalse(timeline(lines)["response_before_reset"])

    def test_only_the_last_request_counts(self):
        result = timeline(IN_ORDER + [REQUEST, RESET, START])
        self.assertFalse(result["response_before_reset"])
        self.assertIsNone(result["cause"])

    def test_a_line_of_another_source_does_not_count(self):
        foreign = line("prvsly", CAUSES[reboot_response.CLOSED_CONSTANT])
        self.assertFalse(timeline([START, REQUEST, foreign, RESET, START])["response_before_reset"])

    def test_another_route_and_last_line_are_read_where_they_are_named(self):
        power_off = line("admin", "192.0.2.1 POST %s 200 board.on-its-way" % POWER_OFF_ROUTE)
        powering_off = line("prvsly", POWERING_OFF)
        result = timeline([START, power_off, CLOSED, powering_off, START], POWER_OFF_ROUTE, POWERING_OFF)
        self.assertTrue(result["response_before_reset"])
        self.assertEqual((result["request"], result["reset"]), (power_off, powering_off))
        for lines in ([START, power_off, CLOSED, RESET, START], [START, REQUEST, CLOSED, powering_off, START]):
            with self.subTest(lines=lines):
                self.assertFalse(timeline(lines, POWER_OFF_ROUTE, POWERING_OFF)["response_before_reset"])


class FakePi:
    """A test Pi that answers what reboot_response.main() asks, restarts on the
    reboot request, and hands out LOG as its log afterwards."""

    def __init__(self, log):
        self.log = log          # The lines read_log() hands out.
        self.boot = BOOT_BEFORE  # The boot status() reports: BOOT_BEFORE until the reboot request.

    def status(self, host):
        """testloop.status(): the current boot, in a test build."""
        return {"boot": self.boot, "test_build": True}

    def request(self, host, path, data=None, method="GET", **_):
        """testloop.request(): ACCEPTED_BODY for the reboot request, which
        moves the boot to BOOT_AFTER, the status (status()) for its route,
        which testloop.wait_for_new_boot() asks, and FILE_BYTES for anything
        else."""
        if path == reboot_response.REBOOT_ROUTE:
            self.boot = BOOT_AFTER
            return ACCEPTED_BODY
        if path == testloop.STATUS_ROUTE:
            return json.dumps(self.status(host)).encode("utf-8")
        return FILE_BYTES

    def read_log(self, host):
        """testloop.read_log(): the lines of LOG."""
        return "\n".join(self.log) + "\n"

    def patches(self):
        """The patches that put this Pi in place of the real one."""
        return [
            mock.patch.object(testloop, "status", self.status),
            mock.patch.object(testloop, "request", self.request),
            mock.patch.object(testloop, "read_log", self.read_log),
            mock.patch.object(testloop, "system_state", lambda host: WORKSPACE_STATE),
            mock.patch.object(testloop, "screenshot", lambda host: b"P6"),
            mock.patch.object(testloop, "wait_for_screen", lambda host, name, seconds: b"P6"),
        ]


class MainTest(unittest.TestCase):
    """The result main() writes from the order it read."""

    def run_main(self, log, host=HOST):
        """main() against a FakePi with LOG; returns its exit code and result.json."""
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        run_dir = directory.name
        with contextlib.ExitStack() as stack:
            for patch in FakePi(log).patches():
                stack.enter_context(patch)
            stack.enter_context(contextlib.redirect_stdout(io.StringIO()))
            acquire = stack.enter_context(mock.patch.object(pilock, "acquire_lease", return_value=(HOST, LEASE_TOKEN)))
            release = stack.enter_context(mock.patch.object(pilock, "release", return_value=None))
            code = reboot_response.main([host, run_dir])
            self.assertEqual(acquire.call_args.args[2], HOST)
            self.assertEqual(release.call_args.args[1], HOST)
            self.assertNotIn(host, testloop.LEASES)
        with open(os.path.join(run_dir, "result.json"), encoding="utf-8") as result:
            report = json.load(result)
        with open(os.path.join(run_dir, "timeline.json"), encoding="utf-8") as saved:
            self.assertEqual(json.load(saved)["segment"], timeline(log)["segment"])
        return code, report

    def test_cm4_restarts_by_its_own_name_under_the_next4_lease(self):
        code, report = self.run_main(IN_ORDER, "nextcm4.fritz.box")
        self.assertEqual((code, report["host"]), (0, "nextcm4.fritz.box"))

    def test_an_answer_before_the_reset_is_reported(self):
        code, report = self.run_main(IN_ORDER)
        self.assertEqual(code, 0)
        self.assertIs(report["response_before_reboot"], True)

    def test_an_answer_completed_after_the_reset_cannot_claim_success(self):
        code, report = self.run_main(CLOSED_AFTER_RESET)
        self.assertEqual(code, 1)
        self.assertIs(report["response_before_reboot"], False)
        self.assertIn("error", report)


if __name__ == "__main__":
    unittest.main()

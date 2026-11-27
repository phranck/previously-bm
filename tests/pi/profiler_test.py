#!/usr/bin/env python3
"""Tests of profiler.py's commands: record starts, waits, stops and
downloads with the download's own deadline, start only starts, fetch takes
the last stopped recording where none runs, convert needs no Pi, each keeps
the recording beside the trace and writes both, and a command that reaches a
Pi needs its lease and sends nothing without it.

    python3 tests/pi/profiler_test.py

The admin is played by a stand-in for testloop.request(), which answers
with the recording core/profiler/recording_fixture_test writes, and the
recording's functions are named with the symbols of profiler_trace_test.py.

Only Python's standard library is needed (docs/adr/0008).
"""

import contextlib
import io
import json
import os
import tempfile
import unittest
import unittest.mock

import profiler
import testloop
from perfetto_trace_test import fields
from profiler_recording_test import RecordingFixture
from profiler_trace_test import SYMBOLS

# The Pi the commands are given, and the session that holds its lease.
HOST = "next5"
WHO = "profiler-test"
# A period a start is given, in microseconds, and the seconds record waits.
PERIOD_US = 500
SECONDS = 2.5
# The status of a stop the admin refuses because no recording runs, and of
# one it refuses because a core did not answer (test_routes.hpp).
CONFLICT = 409
UNAVAILABLE = 503
REASON_CORE_SILENT = "test.profile-core-silent"
# The period and the seconds held the stand-in's stop answers; the tool only
# prints them.
STOP_PERIOD_US = 1000
STOP_SECONDS_HELD = 1.5


class Admin:
    """A stand-in for testloop.request() that answers the profiler's routes
    and counts what it was sent: CALLS holds (path, method, answer_seconds).
    STOP_REFUSAL, where set, is the (status, reason) a stop is refused with,
    and EXTRA_BYTES what the stop's answer adds to the recording's size."""

    def __init__(self, recording):
        self.recording = recording
        self.calls = []
        self.stop_refusal = None
        self.extra_bytes = 0

    def request(self, host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
        """Answers one request as the Pi's admin would."""
        self.calls.append((path, method, answer_seconds))
        if path == profiler.STOP_ROUTE and self.stop_refusal is not None:
            status, reason = self.stop_refusal
            raise testloop.Refused(method, path, status, json.dumps({"reason": reason}))
        if path == profiler.STOP_ROUTE:
            return json.dumps({profiler.PERIOD_KEY: STOP_PERIOD_US, profiler.SECONDS_HELD_KEY: STOP_SECONDS_HELD,
                               profiler.BYTES_KEY: len(self.recording) + self.extra_bytes}).encode()
        if path == profiler.PROFILE_ROUTE:
            return self.recording
        return b'{"ok":true}'


class CommandTest(unittest.TestCase):
    """Each command sends what it should and writes what it should."""

    @classmethod
    def setUpClass(cls):
        RecordingFixture.load()

    def setUp(self):
        self.admin = Admin(RecordingFixture.data)
        folder = tempfile.TemporaryDirectory(prefix="previously-profiler-")
        self.addCleanup(folder.cleanup)
        self.trace = os.path.join(folder.name, "profiles", "next5.pftrace")
        self.kept = os.path.join(folder.name, "profiles", "next5" + profiler.RECORDING_EXTENSION)
        self.sleeps = []
        for patch in (unittest.mock.patch.object(testloop, "request", self.admin.request),
                      unittest.mock.patch.object(testloop, "require_lease", self.require_lease),
                      unittest.mock.patch.object(profiler.time, "sleep", self.sleeps.append),
                      unittest.mock.patch.object(profiler, "symbols_for", lambda recording: SYMBOLS)):
            patch.start()
            self.addCleanup(patch.stop)

    @staticmethod
    def require_lease(host, who):
        """The lease check for a session that holds the lease: refuses only
        a command without WHO, as testloop.require_lease() does."""
        if who is None:
            raise testloop.NoLease(testloop.EXIT_NO_WHO, "no session")

    def run_command(self, *arguments):
        """profiler.main() with ARGUMENTS, its output kept; returns its exit
        status and what it printed."""
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed), contextlib.redirect_stderr(printed):
            status = profiler.main(list(arguments))
        return status, printed.getvalue()

    def assert_written(self):
        """The recording is kept beside the trace, and the trace holds
        packets."""
        with open(self.kept, "rb") as kept:
            self.assertEqual(kept.read(), RecordingFixture.data)
        with open(self.trace, "rb") as trace:
            self.assertTrue(fields(trace.read()))

    def test_record(self):
        """record starts with the period, waits, stops, downloads with
        DOWNLOAD_SECONDS, keeps and converts, and prints the summary."""
        status, printed = self.run_command("record", HOST, self.trace, "--seconds", str(SECONDS),
                                           "--period-us", str(PERIOD_US), "--who", WHO)
        self.assertEqual(status, profiler.EXIT_OK, printed)
        self.assertEqual(self.admin.calls, [
            ("%s?%s=%d" % (profiler.START_ROUTE, profiler.PERIOD_KEY, PERIOD_US), "POST", None),
            (profiler.STOP_ROUTE, "POST", None),
            (profiler.PROFILE_ROUTE, "GET", profiler.DOWNLOAD_SECONDS)])
        self.assertEqual(self.sleeps, [SECONDS])
        self.assert_written()
        self.assertIn("Core 1, m68k:", printed)

    def test_record_at_the_default_period(self):
        """record without a period starts without a query, and waits
        DEFAULT_SECONDS without a time."""
        status, printed = self.run_command("record", HOST, self.trace, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_OK, printed)
        self.assertEqual(self.admin.calls[0], (profiler.START_ROUTE, "POST", None))
        self.assertEqual(self.sleeps, [profiler.DEFAULT_SECONDS])

    def test_start(self):
        """start sends the start and nothing else."""
        status, printed = self.run_command("start", HOST, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_OK, printed)
        self.assertEqual(self.admin.calls, [(profiler.START_ROUTE, "POST", None)])

    def test_fetch_without_a_recording_running(self):
        """fetch takes the last stopped recording where the stop is refused
        because none runs."""
        self.admin.stop_refusal = (CONFLICT, profiler.REASON_NOT_RECORDING)
        status, printed = self.run_command("fetch", HOST, self.trace, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_OK, printed)
        self.assertEqual([call[0] for call in self.admin.calls], [profiler.STOP_ROUTE, profiler.PROFILE_ROUTE])
        self.assert_written()

    def test_fetch_after_another_refusal(self):
        """A stop refused for another reason ends fetch before the download."""
        self.admin.stop_refusal = (UNAVAILABLE, REASON_CORE_SILENT)
        status, printed = self.run_command("fetch", HOST, self.trace, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_FAILED)
        self.assertIn(REASON_CORE_SILENT, printed)
        self.assertEqual([call[0] for call in self.admin.calls], [profiler.STOP_ROUTE])

    def test_download_of_another_size(self):
        """A recording of another size than the stop said is refused, and
        nothing is written."""
        self.admin.extra_bytes = 1
        status, _ = self.run_command("fetch", HOST, self.trace, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_FAILED)
        self.assertFalse(os.path.exists(self.kept))

    def test_convert(self):
        """convert writes the trace of a kept recording and asks no Pi."""
        os.makedirs(os.path.dirname(self.kept))
        with open(self.kept, "wb") as kept:
            kept.write(RecordingFixture.data)
        status, printed = self.run_command("convert", self.kept, self.trace)
        self.assertEqual(status, profiler.EXIT_OK, printed)
        self.assertEqual(self.admin.calls, [])
        self.assert_written()

    def test_without_the_lease(self):
        """A command that reaches a Pi without --who exits with
        testloop.EXIT_NO_WHO and sends nothing."""
        status, _ = self.run_command("record", HOST, self.trace)
        self.assertEqual(status, testloop.EXIT_NO_WHO)
        self.assertEqual(self.admin.calls, [])

    def test_trace_named_like_a_recording(self):
        """A trace named with RECORDING_EXTENSION is refused before the Pi is
        asked anything."""
        status, _ = self.run_command("record", HOST, self.kept, "--who", WHO)
        self.assertEqual(status, profiler.EXIT_FAILED)
        self.assertEqual(self.admin.calls, [])


if __name__ == "__main__":
    unittest.main()

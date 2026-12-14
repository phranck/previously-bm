#!/usr/bin/env python3
"""Tests of update_check.py's reading of the admin's update answers, without a Pi.

    python3 tests/pi/update_check_test.py
"""

import unittest
from unittest import mock

import update_check


class LeaseTest(unittest.TestCase):
    def test_cm4_extends_next4(self):
        with mock.patch.object(update_check.subprocess, "run") as run:
            run.return_value.returncode = 0
            update_check.extend_lease("nextcm4.local", "tester")
            self.assertEqual(run.call_args.args[0][2:4], ["extend", "next4"])


class FailureTest(unittest.TestCase):
    def test_a_record_that_runs_or_went_through_is_no_failure(self):
        self.assertIsNone(update_check.failure(None))
        self.assertIsNone(update_check.failure({"ok": None, "failed": None}))
        self.assertIsNone(update_check.failure({"ok": True, "failed": None}))

    def test_a_failed_record_names_its_reason(self):
        self.assertEqual(update_check.failure({"ok": False, "failed": {"reason": "kernel.wrong-digest"}}),
                         "kernel.wrong-digest")


class AnswerTest(unittest.TestCase):
    def test_the_answer_names_what_is_expected(self):
        update_check.require_answer({"installed": "0.2.0", "published": "0.2.1-test", "newer": True, "progress": None},
                                    "0.2.0", "0.2.1-test", True)

    def test_another_release_is_refused(self):
        with self.assertRaises(update_check.UpdateCheckError):
            update_check.require_answer({"installed": "0.2.0", "published": "0.2.0", "newer": False},
                                        "0.2.0", "0.2.1-test", True)

    def test_the_notes_name_their_newest_release(self):
        answer = {"versions": [{"first": "0.2.1-test", "last": "0.2.1-test"}, {"first": "0.2.0", "last": "0.2.0"}]}
        self.assertEqual(update_check.newest_in_notes(answer), "0.2.1-test")
        self.assertIsNone(update_check.newest_in_notes({"versions": []}))


class LookupLogTest(unittest.TestCase):
    def test_only_lookup_lines_count(self):
        log = ("00:00:09.76 admin: Release lookup: not ready, status 0, 0 bytes, no list read\n"
               "00:00:10.00 admin: 10.0.0.193 GET /api/update 200\n")
        self.assertEqual(update_check.lookups_in(log), [log.splitlines()[0]])
        self.assertEqual(update_check.lookups_in("00:00:10.00 admin: 10.0.0.193 GET /api/update 200\n"), [])


class ChoiceTest(unittest.TestCase):
    def test_the_option_names_the_choice(self):
        self.assertEqual(update_check.take_choice(["host", "--choice", "manual", "kernel"]), (["host", "kernel"], False))
        self.assertEqual(update_check.take_choice(["--choice", "automatic"]), ([], True))

    def test_a_missing_or_unknown_choice_names_none(self):
        self.assertEqual(update_check.take_choice(["host"]), (["host"], None))
        self.assertIsNone(update_check.take_choice(["host", "--choice", "never"])[1])
        self.assertIsNone(update_check.take_choice(["host", "--choice"])[1])

    def test_the_answer_says_ok_and_the_choice(self):
        update_check.require_chosen({"ok": True, "automatic": False}, False)
        for answer in ({"ok": False, "automatic": False}, {"ok": True, "automatic": True}, {"automatic": False}):
            with self.assertRaises(update_check.UpdateCheckError):
                update_check.require_chosen(answer, False)


if __name__ == "__main__":
    unittest.main()

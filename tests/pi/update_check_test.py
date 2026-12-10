#!/usr/bin/env python3
"""Tests of update_check.py's reading of the admin's update answers, without a Pi.

    python3 tests/pi/update_check_test.py
"""

import unittest

import update_check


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


if __name__ == "__main__":
    unittest.main()

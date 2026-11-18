#!/usr/bin/env python3
"""Tests of `tests/circle/red_run.py`: which runs count as a failure without the change.

    python3 tests/circle/red_run_test.py

This file is part of Previously. See LICENSE for licensing details.
"""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import red_run  # noqa: E402  (the module is found through the path above)

#: The exit status of a test whose checks failed (`prvsly::test::Finish()`).
FAILED_CHECKS = 1
#: The status `subprocess` gives a program that `SIGABRT` stopped, as a
#: failed `assert()` of Circle's does (`tests/circle/stubs/assertion_failed.cpp`).
ABORTED = -6


class VerdictTest(unittest.TestCase):
    """Only a test that built and ended with a failure is evidence."""

    def test_failed_checks_are_red(self) -> None:
        self.assertIs(red_run.verdict(True, False, FAILED_CHECKS), red_run.Verdict.RED)

    def test_an_abort_is_red(self) -> None:
        self.assertIs(red_run.verdict(True, False, ABORTED), red_run.Verdict.RED)

    def test_a_pass_is_green(self) -> None:
        self.assertIs(red_run.verdict(True, False, 0), red_run.Verdict.GREEN)

    def test_a_timeout_is_a_hang_whatever_the_status(self) -> None:
        self.assertIs(red_run.verdict(True, True, None), red_run.Verdict.HANG)

    def test_a_test_that_did_not_build_never_ran(self) -> None:
        self.assertIs(red_run.verdict(False, False, None), red_run.Verdict.NOT_BUILT)


if __name__ == "__main__":
    unittest.main()

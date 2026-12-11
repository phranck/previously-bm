#!/usr/bin/env python3
"""Tests of version.py: the release and the Control Board's release are numbers
of three parts, the product has a name, and the commit is the checkout's
short hash, marked dirty once a tracked file changes and unknown outside
git.

    python3 scripts/build/version_test.py
"""

import os
import re
import subprocess
import tempfile
import unittest

import version

TRACKED_FILE = "tracked.txt"


def git(folder, *arguments):
    """Runs git in FOLDER, quietly, with an author of its own."""
    subprocess.run(["git", "-C", folder, "-c", "user.name=Test", "-c", "user.email=test@example.invalid"]
                   + list(arguments), check=True, capture_output=True)


#: A release: three numbers without leading zeros.
RELEASE_PATTERN = r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$"


class ReleaseTest(unittest.TestCase):
    def test_the_release_has_three_numbers(self):
        self.assertRegex(version.RELEASE, RELEASE_PATTERN)

    def test_the_control_boards_release_has_three_numbers(self):
        self.assertRegex(version.CONTROL_BOARD_RELEASE, RELEASE_PATTERN)

    def test_the_product_is_named(self):
        self.assertEqual(version.PRODUCT, "Previously BM")


class CommitTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = self.folder.name

    def tearDown(self):
        self.folder.cleanup()

    def write(self, text):
        """Writes TEXT to the tracked file."""
        with open(os.path.join(self.root, TRACKED_FILE), "w", encoding="utf-8") as tracked:
            tracked.write(text)

    def commit_once(self):
        """A repository at the test's root with one commit of the tracked file."""
        git(self.root, "init", "--quiet")
        self.write("first\n")
        git(self.root, "add", TRACKED_FILE)
        git(self.root, "commit", "--quiet", "-m", "First")

    def test_a_clean_checkout_gives_its_short_hash(self):
        self.commit_once()
        self.assertRegex(version.commit(self.root), r"^[0-9a-f]{7,}$")

    def test_a_changed_tracked_file_makes_it_dirty(self):
        self.commit_once()
        clean = version.commit(self.root)
        self.write("changed\n")
        self.assertEqual(version.commit(self.root), clean + version.DIRTY_SUFFIX)

    def test_an_untracked_file_leaves_it_clean(self):
        self.commit_once()
        clean = version.commit(self.root)
        with open(os.path.join(self.root, "untracked.txt"), "w", encoding="utf-8") as untracked:
            untracked.write("new\n")
        self.assertEqual(version.commit(self.root), clean)

    def test_outside_git_it_is_unknown(self):
        self.assertEqual(version.commit(self.root), version.UNKNOWN_COMMIT)


class OutputTest(unittest.TestCase):
    def test_without_an_option_it_gives_the_release_and_the_commit(self):
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "version.py")
        printed = subprocess.run(["python3", script], check=True, capture_output=True, text=True).stdout
        self.assertRegex(printed, r"^%s \([0-9a-f]+(-dirty)?\)\n$" % re.escape(version.RELEASE))

    def test_each_option_gives_its_value_alone(self):
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "version.py")
        for option, value in (("--release", version.RELEASE), ("--control-board", version.CONTROL_BOARD_RELEASE),
                              ("--product", version.PRODUCT)):
            printed = subprocess.run(["python3", script, option], check=True, capture_output=True, text=True).stdout
            self.assertEqual(printed, value + "\n", option)


if __name__ == "__main__":
    unittest.main()

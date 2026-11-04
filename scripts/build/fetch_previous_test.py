#!/usr/bin/env python3
"""Tests of fetch_previous.py: the export leaves out what the pin lists,
replaces the old tree whole, pins the revision that last changed the
trunk, and leaves the old tree and the pin alone when it fails.

    python3 scripts/build/fetch_previous_test.py

The repository is a local one that svnadmin makes, read through a file://
URL; without svn those tests are skipped.
"""

import os
import shutil
import subprocess
import tempfile
import unittest

import fetch_previous

LEFT_OUT = ["src/*.BIN", "src/dimension/i860*", "disks"]
# The trunk's files, and which of them the export keeps.
TRUNK = {
    "src/main.c": True,
    "src/Rev_2.5_v66.BIN": False,
    "src/dimension/i860cpu.cpp": False,
    "src/dimension/dimension.cpp": True,
    "disks/blank.sd": False,
    "readme.txt": True,
}
HAVE_SVN = shutil.which("svn") is not None and shutil.which("svnadmin") is not None


def write(root, path, text="x\n"):
    """Writes TEXT to PATH under ROOT, making its folders."""
    target = os.path.join(root, path)
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "w", encoding="utf-8") as output:
        output.write(text)


def files_in(root):
    """Every file under ROOT, as sorted paths from it."""
    return sorted(os.path.relpath(os.path.join(folder, name), root)
                  for folder, _, names in os.walk(root) for name in names)


class LeaveOutTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        for path in TRUNK:
            write(self.folder.name, path)

    def tearDown(self):
        self.folder.cleanup()

    def test_what_the_patterns_match_goes_and_the_rest_stays(self):
        gone = fetch_previous.leave_out(self.folder.name, LEFT_OUT)
        self.assertEqual(gone, ["disks", "src/Rev_2.5_v66.BIN", "src/dimension/i860cpu.cpp"])
        self.assertEqual(files_in(self.folder.name), sorted(path for path, kept in TRUNK.items() if kept))

    def test_a_pattern_that_matches_nothing_changes_nothing(self):
        self.assertEqual(fetch_previous.leave_out(self.folder.name, ["src/*.ROM"]), [])
        self.assertEqual(files_in(self.folder.name), sorted(TRUNK))


@unittest.skipUnless(HAVE_SVN, "svn and svnadmin are not installed")
class FetchTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        root = self.folder.name
        repository = os.path.join(root, "repository")
        subprocess.run(["svnadmin", "create", repository], check=True, capture_output=True)
        trunk = os.path.join(root, "trunk")
        for path in TRUNK:
            write(trunk, path)
        self.url = "file://" + repository + "/trunk"
        subprocess.run(["svn", "import", "--quiet", "-m", "First", trunk, self.url],
                       check=True, capture_output=True)
        # A second revision that changes the repository outside the trunk,
        # so HEAD is not the revision that last changed it.
        subprocess.run(["svn", "mkdir", "--quiet", "-m", "Elsewhere", "file://" + repository + "/branches"],
                       check=True, capture_output=True)
        self.pin_path = os.path.join(root, "previous.json")
        fetch_previous.write_pin({"url": self.url, "revision": 1, "left_out": LEFT_OUT}, self.pin_path)
        self.destination = os.path.join(root, "third_party", "previous")
        write(self.destination, "old.c")

    def tearDown(self):
        self.folder.cleanup()

    def test_the_pinned_revision_replaces_the_tree_without_what_is_left_out(self):
        self.assertEqual(fetch_previous.fetch(None, self.pin_path, self.destination), 1)
        self.assertEqual(files_in(self.destination), sorted(path for path, kept in TRUNK.items() if kept))

    def test_head_pins_the_revision_that_last_changed_the_trunk(self):
        self.assertEqual(fetch_previous.fetch("HEAD", self.pin_path, self.destination), 1)
        self.assertEqual(fetch_previous.read_pin(self.pin_path)["revision"], 1)

    def test_a_failed_export_leaves_the_tree_and_the_pin(self):
        with self.assertRaises(fetch_previous.PreviousError):
            fetch_previous.fetch("99", self.pin_path, self.destination)
        self.assertEqual(files_in(self.destination), ["old.c"])
        self.assertEqual(fetch_previous.read_pin(self.pin_path)["revision"], 1)


if __name__ == "__main__":
    unittest.main()

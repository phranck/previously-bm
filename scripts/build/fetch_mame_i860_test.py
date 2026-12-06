#!/usr/bin/env python3
"""Tests of third_party/mame-i860 and fetch_mame_i860.py: the tree's decoder
is MAME's file at the pinned commit, byte for byte, and the folder holds
nothing else of MAME's; a fetch restores a changed file, keeps an unchanged
one, refuses a file without the pinned digest, and pins a new commit with
its file's digest.

    python3 scripts/build/fetch_mame_i860_test.py

The fetches read a repository of raw files in a temporary folder through a
file:// address, so no case needs the network.
"""

import os
import tempfile
import unittest

import fetch_mame_i860
import pinned

# The two commits of the temporary repository, and what the decoder holds at each.
OLD_COMMIT = "0" * 40
NEW_COMMIT = "1" * 40
OLD_TEXT = b"// the decoder at the old commit\n"
NEW_TEXT = b"// the decoder at the new commit\n"


class TreeTest(unittest.TestCase):
    """The tree's copy of MAME's decoder."""

    def test_the_decoder_is_the_pinned_file(self):
        """Any edit of third_party/mame-i860/i860dec.hxx fails here: a change
        to MAME's code is a patch in patches/mame-i860/."""
        pin = fetch_mame_i860.read_pin()
        path = os.path.join(fetch_mame_i860.DESTINATION, fetch_mame_i860.FILE_NAME)
        self.assertEqual(pinned.sha256_of(path), pin["sha256"],
                         "%s differs from MAME's %s at %s" % (path, pin["path"], pin["commit"]))

    def test_the_folder_holds_the_decoder_its_license_and_its_readme(self):
        self.assertEqual(sorted(os.listdir(fetch_mame_i860.DESTINATION)), sorted(fetch_mame_i860.FILES))


class FetchTest(unittest.TestCase):
    """What a fetch does to the folder and the pin."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        root = self.folder.name
        self.raw = os.path.join(root, "raw")
        self.path = "src/devices/cpu/i860/" + fetch_mame_i860.FILE_NAME
        for commit, text in ((OLD_COMMIT, OLD_TEXT), (NEW_COMMIT, NEW_TEXT)):
            self.write(os.path.join(self.raw, commit, self.path), text)
        self.pin_path = os.path.join(root, "mame_i860.json")
        self.destination = os.path.join(root, "mame-i860")
        self.target = os.path.join(self.destination, fetch_mame_i860.FILE_NAME)
        self.write(self.target, OLD_TEXT)
        fetch_mame_i860.write_pin({"raw": "file://" + self.raw, "commit": OLD_COMMIT, "path": self.path,
                                   "sha256": pinned.sha256_of(self.target)}, self.pin_path)

    @staticmethod
    def write(path, data):
        """Writes the bytes DATA to PATH, making its folders."""
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as output:
            output.write(data)

    @staticmethod
    def read(path):
        """The bytes of the file at PATH."""
        with open(path, "rb") as content:
            return content.read()

    def fetch(self, commit=None):
        """fetch_mame_i860.fetch of COMMIT in the test's folder."""
        return fetch_mame_i860.fetch(commit, self.pin_path, self.destination)

    def test_a_changed_file_is_restored(self):
        self.write(self.target, b"// edited in place\n")
        self.fetch()
        self.assertEqual(self.read(self.target), OLD_TEXT)

    def test_an_unchanged_file_is_kept(self):
        times = os.stat(self.target).st_mtime_ns
        self.fetch()
        self.assertEqual(os.stat(self.target).st_mtime_ns, times)

    def test_a_file_without_the_pinned_digest_is_refused(self):
        self.write(os.path.join(self.raw, OLD_COMMIT, self.path), b"// not the pinned file\n")
        self.write(self.target, b"// edited in place\n")
        with self.assertRaises(pinned.PinError):
            self.fetch()
        self.assertEqual(self.read(self.target), b"// edited in place\n")

    def test_a_new_commit_is_fetched_and_pinned_with_its_digest(self):
        self.fetch(NEW_COMMIT)
        self.assertEqual(self.read(self.target), NEW_TEXT)
        pin = fetch_mame_i860.read_pin(self.pin_path)
        self.assertEqual(pin["commit"], NEW_COMMIT)
        self.assertEqual(pin["sha256"], pinned.sha256_of(self.target))

    def test_a_commit_that_cannot_be_fetched_leaves_the_file_and_the_pin(self):
        with self.assertRaises(pinned.PinError):
            self.fetch("2" * 40)
        self.assertEqual(self.read(self.target), OLD_TEXT)
        self.assertEqual(fetch_mame_i860.read_pin(self.pin_path)["commit"], OLD_COMMIT)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of pinned.py: a file is kept only with its pinned digest, a file
already there with it is not fetched again, one there without it is fetched
again, and a file that can't be fetched leaves nothing behind.

    python3 scripts/build/pinned_test.py

The source is a local file, read through a file:// URL.
"""

import contextlib
import hashlib
import io
import os
import pathlib
import tempfile
import unittest

import pinned

CONTENT = b"the pinned file"
OTHER_CONTENT = b"something else"
NAME = "the file"


class FetchTest(unittest.TestCase):
    def setUp(self):
        # The fetch lines it prints stay out of the test's output.
        self.quiet = contextlib.redirect_stdout(io.StringIO())
        self.quiet.__enter__()
        self.folder = tempfile.TemporaryDirectory()
        self.source = os.path.join(self.folder.name, "source.bin")
        pathlib.Path(self.source).write_bytes(CONTENT)
        self.url = pathlib.Path(self.source).as_uri()
        self.sha256 = hashlib.sha256(CONTENT).hexdigest()
        self.cache = os.path.join(self.folder.name, "cache")
        self.target = os.path.join(self.cache, "kept.bin")

    def tearDown(self):
        self.folder.cleanup()
        self.quiet.__exit__(None, None, None)

    def test_a_file_with_its_digest_is_kept(self):
        self.assertEqual(pinned.fetch(self.url, self.sha256, self.target, NAME), self.target)
        self.assertEqual(pathlib.Path(self.target).read_bytes(), CONTENT)

    def test_a_file_with_another_digest_is_refused_and_not_kept(self):
        with self.assertRaises(pinned.PinError):
            pinned.fetch(self.url, hashlib.sha256(OTHER_CONTENT).hexdigest(), self.target, NAME)
        self.assertEqual(os.listdir(self.cache), [])

    def test_a_file_there_with_its_digest_is_not_fetched_again(self):
        pinned.fetch(self.url, self.sha256, self.target, NAME)
        os.remove(self.source)
        self.assertEqual(pathlib.Path(pinned.fetch(self.url, self.sha256, self.target, NAME)).read_bytes(), CONTENT)

    def test_a_file_there_without_its_digest_is_fetched_again(self):
        os.makedirs(self.cache)
        pathlib.Path(self.target).write_bytes(OTHER_CONTENT)
        pinned.fetch(self.url, self.sha256, self.target, NAME)
        self.assertEqual(pathlib.Path(self.target).read_bytes(), CONTENT)

    def test_a_file_that_cant_be_fetched_leaves_nothing_behind(self):
        os.remove(self.source)
        with self.assertRaises(pinned.PinError):
            pinned.fetch(self.url, self.sha256, self.target, NAME)
        self.assertEqual(os.listdir(self.cache), [])


if __name__ == "__main__":
    unittest.main()

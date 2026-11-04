#!/usr/bin/env python3
"""Tests of docs_fonts.py: a face is taken out of its pinned archive into the
cache, an archive that is not the pinned one is refused and not kept, and
each face gets its @font-face rule.

    python3 scripts/build/docs_fonts_test.py

The archive is a local one, read through a file:// URL.
"""

import contextlib
import io
import os
import pathlib
import tarfile
import tempfile
import unittest

import docs_fonts
import pinned

FONT = b"not a real font, only its bytes"
MEMBER = "package/files/face-normal.woff2"
FACE = docs_fonts.Face("Some Face", "normal", "400", "archive", MEMBER)


class FaceFileTest(unittest.TestCase):
    def setUp(self):
        # The fetch lines it prints stay out of the test's output.
        self.quiet = contextlib.redirect_stdout(io.StringIO())
        self.quiet.__enter__()
        self.folder = tempfile.TemporaryDirectory()
        source = os.path.join(self.folder.name, "archive.tgz")
        with tarfile.open(source, "w:gz") as packed:
            entry = tarfile.TarInfo(MEMBER)
            entry.size = len(FONT)
            packed.addfile(entry, io.BytesIO(FONT))
        self.url = pathlib.Path(source).as_uri()
        self.sha256 = pinned.sha256_of(source)
        self.cache = os.path.join(self.folder.name, "cache")

    def tearDown(self):
        self.folder.cleanup()
        self.quiet.__exit__(None, None, None)

    def test_the_face_comes_out_of_the_pinned_archive(self):
        archives = {"archive": {"url": self.url, "sha256": self.sha256}}
        path = docs_fonts.face_file(FACE, self.cache, archives)
        self.assertEqual(pathlib.Path(path).read_bytes(), FONT)
        self.assertEqual(os.path.basename(path), "face-normal.woff2")

    def test_an_archive_that_is_not_the_pinned_one_is_refused_and_not_kept(self):
        archives = {"archive": {"url": self.url, "sha256": "0" * len(self.sha256)}}
        with self.assertRaises(docs_fonts.FontError):
            docs_fonts.face_file(FACE, self.cache, archives)
        self.assertEqual(os.listdir(self.cache), [])

    def test_a_member_the_archive_lacks_is_refused(self):
        archives = {"archive": {"url": self.url, "sha256": self.sha256}}
        with self.assertRaises(docs_fonts.FontError):
            docs_fonts.face_file(FACE._replace(member="package/files/other.woff2"), self.cache, archives)


class FaceRulesTest(unittest.TestCase):
    def test_each_face_reads_its_file_in_its_format(self):
        rules = docs_fonts.face_rules([FACE, docs_fonts.Face("Code", "normal", "700", "archive", "Code-Bold.ttf")])
        self.assertIn('font-family: "Some Face";', rules)
        self.assertIn('src: url("face-normal.woff2") format("woff2");', rules)
        self.assertIn('src: url("Code-Bold.ttf") format("truetype");', rules)
        self.assertEqual(rules.count("@font-face"), 2)


if __name__ == "__main__":
    unittest.main()

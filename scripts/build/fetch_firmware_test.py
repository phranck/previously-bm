#!/usr/bin/env python3
"""Tests of fetch_firmware.py: a file reaches the card and the cache only
with its listed digest, a cached file is used without fetching it again
and fetched again once it no longer has its digest, and a licence text is
taken out of a Debian copyright file.

    python3 scripts/build/fetch_firmware_test.py

The source is a local folder, which curl reads through a file:// URL.
"""

import contextlib
import hashlib
import io
import os
import tempfile
import unittest

import fetch_firmware

SOURCE = "test-source"
COMMIT = "0123abc"
FILE_PATH = "boot/start4.elf"
CARD_PATH = "start4.elf"
CONTENT = b"the firmware"
OTHER_CONTENT = b"something else"
COPYRIGHT_PATH = "debian/copyright"
# A Debian copyright file's licence paragraphs, as firmware-nonfree's has
# them: each from its "License:" line up to the next one.
COPYRIGHT = (b"Files: *\n"
             b"License: First\n"
             b" The first text.\n"
             b" .\n"
             b" Its second paragraph.\n"
             b"\n"
             b"License: Second\n"
             b" The second text.\n")
FIRST_SECTION = "License: First\n The first text.\n .\n Its second paragraph.\n\n"


def sha256(data):
    """DATA's SHA-256 as hex."""
    return hashlib.sha256(data).hexdigest()


class FetchTest(unittest.TestCase):
    def setUp(self):
        # The fetch lines it prints stay out of the test's output.
        self.quiet = contextlib.redirect_stdout(io.StringIO())
        self.quiet.__enter__()
        self.folder = tempfile.TemporaryDirectory()
        self.source = os.path.join(self.folder.name, "source")
        self.card = os.path.join(self.folder.name, "card")
        self.cache = os.path.join(self.folder.name, "cache")
        self.write_source(FILE_PATH, CONTENT)
        self.write_source(COPYRIGHT_PATH, COPYRIGHT)

    def tearDown(self):
        self.folder.cleanup()
        self.quiet.__exit__(None, None, None)

    def write_source(self, path, data):
        """Puts DATA at PATH in the source folder, at COMMIT."""
        target = os.path.join(self.source, COMMIT, path)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as output:
            output.write(data)

    def manifest(self, entries):
        """A list of ENTRIES from the local source."""
        url = "file://" + self.source + "/{commit}/"
        return {"sources": {SOURCE: {"url": url, "commit": COMMIT}}, "files": entries}

    def entry(self, digest=None):
        """The test file's entry, with its digest unless DIGEST is given."""
        return {"card": CARD_PATH, "source": SOURCE, "path": FILE_PATH, "sha256": digest or sha256(CONTENT)}

    def read_card(self, path):
        """The card's file at PATH."""
        with open(os.path.join(self.card, path), "rb") as card_file:
            return card_file.read()

    def cache_files(self):
        """Every file in the cache, as paths from it."""
        return sorted(os.path.relpath(os.path.join(folder, name), self.cache)
                      for folder, _, names in os.walk(self.cache) for name in names)

    def test_a_file_with_its_digest_reaches_the_card(self):
        fetch_firmware.put(self.manifest([self.entry()]), self.card, self.cache)
        self.assertEqual(self.read_card(CARD_PATH), CONTENT)
        self.assertEqual(self.cache_files(), [os.path.join("firmware", SOURCE, COMMIT, FILE_PATH)])

    def test_a_file_with_another_digest_is_refused(self):
        with self.assertRaises(fetch_firmware.FirmwareError):
            fetch_firmware.put(self.manifest([self.entry(sha256(OTHER_CONTENT))]), self.card, self.cache)
        self.assertFalse(os.path.exists(os.path.join(self.card, CARD_PATH)))
        self.assertEqual(self.cache_files(), [])

    def test_a_cached_file_is_not_fetched_again(self):
        manifest = self.manifest([self.entry()])
        fetch_firmware.put(manifest, self.card, self.cache)
        os.remove(os.path.join(self.source, COMMIT, FILE_PATH))
        os.remove(os.path.join(self.card, CARD_PATH))
        fetch_firmware.put(manifest, self.card, self.cache)
        self.assertEqual(self.read_card(CARD_PATH), CONTENT)

    def test_a_cached_file_without_its_digest_is_fetched_again(self):
        manifest = self.manifest([self.entry()])
        fetch_firmware.put(manifest, self.card, self.cache)
        with open(os.path.join(self.cache, "firmware", SOURCE, COMMIT, FILE_PATH), "wb") as cached:
            cached.write(OTHER_CONTENT)
        fetch_firmware.put(manifest, self.card, self.cache)
        self.assertEqual(self.read_card(CARD_PATH), CONTENT)

    def test_a_licence_text_is_its_section(self):
        entry = {"card": "LICENCE.first", "source": SOURCE, "path": COPYRIGHT_PATH,
                 "sha256": sha256(COPYRIGHT), "section": "First"}
        fetch_firmware.put(self.manifest([entry]), self.card, self.cache)
        self.assertEqual(self.read_card("LICENCE.first").decode(), FIRST_SECTION)

    def test_a_missing_section_is_refused(self):
        entry = {"card": "LICENCE.third", "source": SOURCE, "path": COPYRIGHT_PATH,
                 "sha256": sha256(COPYRIGHT), "section": "Third"}
        with self.assertRaises(fetch_firmware.FirmwareError):
            fetch_firmware.put(self.manifest([entry]), self.card, self.cache)


class ListTest(unittest.TestCase):
    def test_the_list_names_each_card_file_once_with_a_known_source(self):
        manifest = fetch_firmware.read_manifest()
        cards = [entry["card"] for entry in manifest["files"]]
        self.assertEqual(len(cards), len(set(cards)))
        for entry in manifest["files"]:
            self.assertIn(entry["source"], manifest["sources"])
            self.assertRegex(entry["sha256"], "^[0-9a-f]{64}$")


if __name__ == "__main__":
    unittest.main()

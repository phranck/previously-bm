#!/usr/bin/env python3
"""Tests of imager_manifest.py: the entries of the Imager manifest and the check that it names its image, on an
image and a Raspberry Pi list of the tests' own. Nothing is fetched.

    python3 scripts/build/imager_manifest_test.py
"""

import hashlib
import json
import lzma
import os
import tempfile
import unittest

import card_image
import imager_manifest

# The tests' unpacked image.
UNPACKED = b"a card image\n" * 1000
# The tests' release number and date.
RELEASE = "1.2.3"
DATE = "2026-12-07"
# A board of Raspberry Pi's list the image does not start on, which the manifest leaves out.
PI3 = {"name": "Raspberry Pi 3", "tags": ["pi3-64bit"], "icon": "https://example.com/pi3.png"}
# The tests' Raspberry Pi list: the two boards the image starts on, in Raspberry Pi's order, and PI3 between them.
OFFICIAL = {"imager": {"devices": [
    {"name": "Raspberry Pi 5", "tags": ["pi5-64bit", "pi5-32bit"], "icon": "https://example.com/pi5.png"},
    PI3,
    {"name": "Raspberry Pi 4", "tags": ["pi4-64bit", "pi4-32bit"], "icon": "https://example.com/pi4.png"},
]}}


class ManifestTest(unittest.TestCase):
    """An image of UNPACKED and its manifest, in a folder of the test's own."""

    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.image = os.path.join(self.scratch.name, card_image.IMAGE_NAME)
        with lzma.open(self.image, "wb", format=lzma.FORMAT_XZ) as file:
            file.write(UNPACKED)
        self.listing = imager_manifest.listing(self.image, OFFICIAL, DATE, RELEASE)
        self.manifest = os.path.join(self.scratch.name, imager_manifest.MANIFEST_NAME)
        with open(self.manifest, "w", encoding="utf-8") as file:
            file.write(imager_manifest.text(self.listing))

    def tearDown(self):
        self.scratch.cleanup()

    def test_each_board_has_an_entry_for_the_image(self):
        entries = self.listing["os_list"]
        self.assertEqual([entry["devices"] for entry in entries], [["pi5-64bit"], ["pi4-64bit"]])
        for entry in entries:
            self.assertEqual(entry["url"], "https://github.com/phranck/previously-bm/releases/download/v1.2.3/previously-bm.img.xz")
            self.assertEqual(entry["extract_size"], len(UNPACKED))
            self.assertEqual(entry["extract_sha256"], hashlib.sha256(UNPACKED).hexdigest())
            self.assertEqual(entry["image_download_size"], os.path.getsize(self.image))
            self.assertEqual(entry["release_date"], DATE)
            self.assertIn(RELEASE, entry["description"])

    def test_the_imager_asks_nothing_to_customize(self):
        self.assertEqual({entry["init_format"] for entry in self.listing["os_list"]}, {"none"})

    def test_every_field_the_imager_wants_is_there(self):
        required = {"name", "description", "icon", "url", "extract_size", "extract_sha256", "image_download_size",
                    "release_date", "devices"}
        for entry in self.listing["os_list"]:
            self.assertLessEqual(required, set(entry))

    def test_the_boards_are_raspberry_pis_own_without_the_others(self):
        self.assertEqual(self.listing["imager"]["devices"], [OFFICIAL["imager"]["devices"][0], OFFICIAL["imager"]["devices"][2]])
        self.assertEqual([entry["icon"] for entry in self.listing["os_list"]],
                         ["https://example.com/pi5.png", "https://example.com/pi4.png"])

    def test_the_written_manifest_reads_back(self):
        with open(self.manifest, encoding="utf-8") as file:
            self.assertEqual(json.load(file), self.listing)
        self.assertEqual(imager_manifest.problems(self.manifest, self.image, RELEASE), [])

    def test_another_image_is_found(self):
        with lzma.open(self.image, "wb", format=lzma.FORMAT_XZ) as file:
            file.write(UNPACKED + b"more\n")
        found = imager_manifest.problems(self.manifest, self.image, RELEASE)
        self.assertTrue(any("extract_sha256" in line for line in found))
        self.assertTrue(any("extract_size" in line for line in found))

    def test_another_release_is_found(self):
        found = imager_manifest.problems(self.manifest, self.image, "9.9.9")
        self.assertEqual(len(found), len(imager_manifest.BOARD_TAGS))
        self.assertTrue(all(" url " in line for line in found))

    def test_a_board_left_out_is_found(self):
        self.listing["os_list"].pop()
        with open(self.manifest, "w", encoding="utf-8") as file:
            file.write(imager_manifest.text(self.listing))
        self.assertEqual(imager_manifest.problems(self.manifest, self.image, RELEASE),
                         ["previously-bm.rpi-imager-manifest has no entry for pi4-64bit"])


if __name__ == "__main__":
    unittest.main()

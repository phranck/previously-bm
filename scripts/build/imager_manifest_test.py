#!/usr/bin/env python3
"""Tests of imager_manifest.py: the entries of the Imager manifest and the check that it names its images, on images
of every known system and a Raspberry Pi list of the tests' own. Nothing is fetched.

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
import known_systems

# The tests' unpacked image of every system, before the system's identifier, so each image differs.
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


def unpacked(system):
    """The tests' unpacked image of the system whose identifier is SYSTEM."""
    return UNPACKED + system.encode()


class ManifestTest(unittest.TestCase):
    """An image of every system and their manifest, in a folder of the test's own."""

    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.folder = self.scratch.name
        self.systems = known_systems.systems()
        for system, _ in self.systems:
            self.write_image(system, unpacked(system))
        self.listing = imager_manifest.listing(self.folder, OFFICIAL, DATE, RELEASE)
        self.manifest = os.path.join(self.scratch.name, imager_manifest.MANIFEST_NAME)
        with open(self.manifest, "w", encoding="utf-8") as file:
            file.write(imager_manifest.text(self.listing))

    def tearDown(self):
        self.scratch.cleanup()

    def write_image(self, system, content):
        """Writes CONTENT as the compressed image of the system whose identifier is SYSTEM."""
        with lzma.open(os.path.join(self.folder, card_image.image_name(system)), "wb", format=lzma.FORMAT_XZ) as file:
            file.write(content)

    def test_each_system_has_an_entry_on_each_board_the_default_first(self):
        entries = self.listing["os_list"]
        self.assertEqual(entries[0]["name"], "Previously with NeXTSTEP 3.3")
        self.assertEqual([(entry["name"], entry["devices"]) for entry in entries],
                         [("Previously with " + name, [tag]) for _, name in self.systems
                          for tag in ["pi5-64bit", "pi4-64bit"]])

    def test_each_entry_names_its_systems_image(self):
        entries = iter(self.listing["os_list"])
        for system, name in self.systems:
            image = os.path.join(self.folder, card_image.image_name(system))
            for _ in imager_manifest.BOARD_TAGS:
                entry = next(entries)
                self.assertEqual(entry["url"], "https://github.com/phranck/previously-bm/releases/download/v1.2.3/"
                                 "previously-bm-%s.img.xz" % system)
                self.assertEqual(entry["extract_size"], len(unpacked(system)))
                self.assertEqual(entry["extract_sha256"], hashlib.sha256(unpacked(system)).hexdigest())
                self.assertEqual(entry["image_download_size"], os.path.getsize(image))
                self.assertEqual(entry["release_date"], DATE)
                # The description names the system the first start fetches, and no source it fetches it from.
                self.assertEqual(entry["description"],
                                 "Previously %s on bare metal. The first start fetches %s." % (RELEASE, name))

    def test_the_imager_writes_its_customization_as_cloud_init(self):
        self.assertEqual({entry["init_format"] for entry in self.listing["os_list"]}, {"cloudinit"})

    def test_every_field_the_imager_wants_is_there(self):
        required = {"name", "description", "icon", "url", "extract_size", "extract_sha256", "image_download_size",
                    "release_date", "devices"}
        for entry in self.listing["os_list"]:
            self.assertLessEqual(required, set(entry))

    def test_the_boards_are_raspberry_pis_own_without_the_others(self):
        self.assertEqual(self.listing["imager"]["devices"], [OFFICIAL["imager"]["devices"][0], OFFICIAL["imager"]["devices"][2]])
        self.assertEqual([entry["icon"] for entry in self.listing["os_list"]],
                         ["https://example.com/pi5.png", "https://example.com/pi4.png"] * len(self.systems))

    def test_the_written_manifest_reads_back(self):
        with open(self.manifest, encoding="utf-8") as file:
            self.assertEqual(json.load(file), self.listing)
        self.assertEqual(imager_manifest.problems(self.manifest, self.folder, RELEASE), [])

    def test_another_image_is_found(self):
        self.write_image("openstep-4.2", unpacked("openstep-4.2") + b"more\n")
        found = imager_manifest.problems(self.manifest, self.folder, RELEASE)
        self.assertEqual(len(found), 3 * len(imager_manifest.BOARD_TAGS))
        self.assertTrue(all("openstep-4.2" in line for line in found))
        self.assertTrue(any("extract_sha256" in line for line in found))
        self.assertTrue(any("extract_size" in line for line in found))

    def test_another_release_is_found(self):
        found = imager_manifest.problems(self.manifest, self.folder, "9.9.9")
        self.assertEqual(len(found), len(self.systems) * len(imager_manifest.BOARD_TAGS))
        self.assertTrue(all(" url " in line for line in found))

    def test_a_board_left_out_is_found(self):
        self.listing["os_list"].pop()
        with open(self.manifest, "w", encoding="utf-8") as file:
            file.write(imager_manifest.text(self.listing))
        self.assertEqual(imager_manifest.problems(self.manifest, self.folder, RELEASE),
                         ["previously-bm.rpi-imager-manifest has no entry for %s on pi4-64bit" % self.systems[-1][0]])


if __name__ == "__main__":
    unittest.main()

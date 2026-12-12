#!/usr/bin/env python3
"""Tests of card_image.py: the image's MBR, its FAT32 partition, the FAT that reaches past it, and the files in it,
on a small card and a system of the tests' own, put there by a stand-in for card-system, and the release's layout.
mtools reads the image back, as it made it.

    python3 scripts/build/card_image_test.py
"""

import contextlib
import filecmp
import io
import lzma
import os
import shutil
import struct
import tempfile
import time
import unittest

import card_image

# How long the tests' images are: `67108864` bytes (64 MiB), the smallest round size whose partition holds enough
# clusters of one sector for FAT32.
TEST_IMAGE_BYTES = 67108864
# The tests' layout: clusters of one sector, and a FAT that reaches to sector `262144` (128 MiB), past the image's end.
TEST_LAYOUT = card_image.Layout(1, 262144)
# The room a system the admin fetches wants free on the card: `2512774400` bytes, `kRoomBytes` in
# interface/admin-disks/known_systems.hpp.
SYSTEM_ROOM_BYTES = 2512774400
# The most reserved sectors a FAT boot sector holds: its field is 16 bits.
MOST_RESERVED_SECTORS = 0xFFFF
# The tests' card: each file's path on the card and its content, a folder and a file in a folder among them.
CARD = {
    "config.txt": b"[pi4]\narm_boost=1\n",
    "cmdline.txt": b"network=wifi\n",
    "previously-pi4.img": bytes(range(256)) * 64,
    "kernel/bcm2711-rpi-4-b.dtb": b"device tree\n",
    "roms/README.txt": b"Your ROMs go here.\r\n",
}
# The folders of the tests' card that hold nothing.
EMPTY_FOLDERS = ["disks"]
# How long the test waits before it makes the same image again: `1.1` seconds, so the clock's second has changed and
# an image dated by it would differ.
SECOND_LATER = 1.1
# What argparse ends with for a call it refuses: `2`.
USAGE_EXIT = 2
# The line minfo prints for a FAT32 file system.
FAT32_LINE = 'disk type="FAT32   "'
# The line minfo prints for the volume's label, padded to its 11 characters.
LABEL_LINE = 'disk label="%-11s"' % card_image.VOLUME_LABEL
# The line minfo prints for the partition's start, which the FAT's boot sector records as its hidden sectors.
HIDDEN_LINE = "hidden sectors: %d" % card_image.PARTITION_START_SECTOR
# The system the tests' images hold.
SYSTEM = "openstep-4.2"
# The files the stand-in for card-system puts into the folder of a system, by their paths on the card: its disk, a
# ROM beside the card's own file in the ROM folder, and previous.cfg.
SYSTEM_FILES = {
    "disks/%s.dd" % SYSTEM: bytes(range(256)) * 32,
    "roms/Rev_3.3_v74.BIN": b"rom\n" * 64,
    "previous.cfg": b"[Boot]\nnBootDevice = 1\n",
}
# The stand-in for card-system: it takes the archive, the system and the folder as card-system does, checks it was
# given the archive named for the system, and writes SYSTEM_FILES with the system's name in the disk's.
PROGRAM_TEXT = """#!/usr/bin/env python3
import os, sys
archive, system, folder = sys.argv[1:]
if os.path.basename(archive) != system + ".7z":
    sys.exit("card-system: not the archive of " + system)
for name, content in %r.items():
    path = os.path.join(folder, name.replace("%s", system))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as file:
        file.write(content)
""" % (SYSTEM_FILES, SYSTEM)


class CardImageTest(unittest.TestCase):
    """An image made of CARD, unpacked and compressed, in a folder of the test's own."""

    @classmethod
    def setUpClass(cls):
        cls.scratch = tempfile.TemporaryDirectory()
        cls.card = os.path.join(cls.scratch.name, "card")
        for name, content in CARD.items():
            path = os.path.join(cls.card, name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as file:
                file.write(content)
        for name in EMPTY_FOLDERS:
            os.makedirs(os.path.join(cls.card, name))
        cls.program = os.path.join(cls.scratch.name, "card-system")
        with open(cls.program, "w", encoding="utf-8") as file:
            file.write(PROGRAM_TEXT)
        os.chmod(cls.program, 0o755)
        cls.archives = os.path.join(cls.scratch.name, "archives")
        os.makedirs(cls.archives)
        open(os.path.join(cls.archives, card_image.ARCHIVE_NAME % SYSTEM), "wb").close()
        cls.system = os.path.join(cls.scratch.name, "system")
        card_image.put_system(os.path.join(cls.archives, card_image.ARCHIVE_NAME % SYSTEM), SYSTEM, cls.system,
                              cls.program)
        cls.raw = os.path.join(cls.scratch.name, "card.img")
        card_image.write_raw(cls.card, cls.raw, TEST_IMAGE_BYTES, TEST_LAYOUT)
        cls.system_raw = os.path.join(cls.scratch.name, "system.img")
        card_image.write_raw(cls.card, cls.system_raw, TEST_IMAGE_BYTES, TEST_LAYOUT, cls.system)
        cls.images = os.path.join(cls.scratch.name, "images")
        os.makedirs(cls.images)
        cls.made = card_image.make_images(cls.card, cls.images, cls.archives, TEST_IMAGE_BYTES, TEST_LAYOUT,
                                          cls.program, [SYSTEM])

    @classmethod
    def tearDownClass(cls):
        cls.scratch.cleanup()

    def target(self, raw=None):
        """What mtools are given to reach the partition of the unpacked image RAW, the image without a system unless
        given."""
        return card_image.MTOOLS_IMAGE % (raw or self.raw, card_image.partition_offset())

    def test_the_mbr_names_one_fat32_partition_to_the_end(self):
        with open(self.raw, "rb") as file:
            sector = file.read(card_image.SECTOR_BYTES)
        self.assertEqual(sector[card_image.BOOT_SIGNATURE_OFFSET:], card_image.BOOT_SIGNATURE)
        self.assertEqual(struct.unpack_from("<I", sector, card_image.DISK_ID_OFFSET)[0], card_image.DISK_ID)
        status, _, kind, _, start, count = card_image.PARTITION_ENTRY.unpack_from(sector, card_image.PARTITION_ENTRY_OFFSET)
        self.assertEqual((status, kind, start), (card_image.INACTIVE, card_image.FAT32_LBA, card_image.PARTITION_START_SECTOR))
        self.assertEqual(start + count, TEST_IMAGE_BYTES // card_image.SECTOR_BYTES)
        rest = sector[card_image.PARTITION_ENTRY_OFFSET + card_image.PARTITION_ENTRY.size:card_image.BOOT_SIGNATURE_OFFSET]
        self.assertEqual(rest, bytes(len(rest)))

    def test_the_partition_is_fat32_with_the_label(self):
        info = card_image.mtools(["minfo", "-i", self.target(), "::"])
        for line in (FAT32_LINE, LABEL_LINE, HIDDEN_LINE):
            self.assertIn(line, info)

    def test_the_fat_reaches_past_the_partition(self):
        info = card_image.mtools(["minfo", "-i", self.target(), "::"])
        self.assertIn("cluster size: %d sectors" % TEST_LAYOUT.cluster_sectors, info)
        self.assertIn("Big fatlen=%d" % card_image.fat_sectors(TEST_LAYOUT), info)
        self.assertIn("reserved (boot) sectors: %d" % card_image.reserved_sectors(TEST_LAYOUT), info)

    def test_the_fat_past_the_partition_is_free(self):
        reserved = card_image.reserved_sectors(TEST_LAYOUT)
        fat = card_image.fat_sectors(TEST_LAYOUT)
        partition = TEST_IMAGE_BYTES // card_image.SECTOR_BYTES - card_image.PARTITION_START_SECTOR
        clusters = (partition - reserved - card_image.FAT_COPIES * fat) // TEST_LAYOUT.cluster_sectors
        start = card_image.partition_offset() + reserved * card_image.SECTOR_BYTES
        tail = (clusters + card_image.FAT_RESERVED_ENTRIES) * card_image.FAT_ENTRY_BYTES
        with open(self.raw, "rb") as file:
            for copy in range(card_image.FAT_COPIES):
                file.seek(start + copy * fat * card_image.SECTOR_BYTES + tail)
                rest = file.read(fat * card_image.SECTOR_BYTES - tail)
                self.assertEqual(rest, bytes(len(rest)))

    def test_the_clusters_start_on_the_alignment(self):
        for layout in (TEST_LAYOUT, card_image.LAYOUT):
            data_start = card_image.reserved_sectors(layout) + card_image.FAT_COPIES * card_image.fat_sectors(layout)
            self.assertEqual(data_start % card_image.DATA_ALIGNMENT_SECTORS, 0)
            self.assertLessEqual(card_image.reserved_sectors(layout), MOST_RESERVED_SECTORS)

    def test_the_release_fat_reaches_as_far_as_an_mbr(self):
        layout = card_image.LAYOUT
        data_start = card_image.reserved_sectors() + card_image.FAT_COPIES * card_image.fat_sectors()
        longest = card_image.MBR_REACH_SECTORS - 1 - card_image.PARTITION_START_SECTOR
        clusters = (longest - data_start) // layout.cluster_sectors + card_image.FAT_RESERVED_ENTRIES
        self.assertLessEqual(clusters * card_image.FAT_ENTRY_BYTES, card_image.fat_sectors() * card_image.SECTOR_BYTES)

    def test_the_release_image_leaves_room_for_a_system(self):
        data_start = card_image.reserved_sectors() + card_image.FAT_COPIES * card_image.fat_sectors()
        partition = card_image.IMAGE_BYTES // card_image.SECTOR_BYTES - card_image.PARTITION_START_SECTOR
        self.assertGreaterEqual((partition - data_start) * card_image.SECTOR_BYTES, SYSTEM_ROOM_BYTES)

    def test_the_partition_holds_the_card_as_it_is(self):
        self.assertEqual(self.differences(filecmp.dircmp(self.card, self.copied(self.raw, "copy"))), [])

    def test_an_image_of_a_system_holds_the_card_and_the_system(self):
        both = os.path.join(self.scratch.name, "both")
        shutil.copytree(self.card, both)
        shutil.copytree(self.system, both, dirs_exist_ok=True)
        copy = self.copied(self.system_raw, "system-copy")
        self.assertEqual(self.differences(filecmp.dircmp(both, copy)), [])
        self.assertTrue(os.path.isfile(os.path.join(copy, "roms", "README.txt")))
        self.assertTrue(os.path.isfile(os.path.join(copy, "disks", SYSTEM + ".dd")))

    def copied(self, raw, name):
        """The folder NAME in the test's folder, with every file of the partition of the unpacked image RAW."""
        copy = os.path.join(self.scratch.name, name)
        os.makedirs(copy)
        card_image.mtools(["mcopy", "-i", self.target(raw), "-s", "-n", "::/*", copy])
        return copy

    def differences(self, comparison, prefix=""):
        """Every path COMPARISON, a filecmp.dircmp, finds on one side only or with another content, below PREFIX."""
        found = [prefix + name for name in comparison.left_only + comparison.right_only + comparison.diff_files]
        _, mismatched, errors = filecmp.cmpfiles(comparison.left, comparison.right, comparison.common_files, shallow=False)
        found.extend(prefix + name for name in mismatched + errors)
        for name, below in comparison.subdirs.items():
            found.extend(self.differences(below, prefix + name + "/"))
        return found

    def test_the_compressed_image_unpacks_to_the_unpacked_one(self):
        self.assertEqual(self.made, [os.path.join(self.images, card_image.image_name(SYSTEM))])
        with lzma.open(self.made[0]) as unpacked, open(self.system_raw, "rb") as raw:
            self.assertEqual(unpacked.read(), raw.read())

    def test_the_same_card_makes_the_same_image(self):
        time.sleep(SECOND_LATER)
        again = os.path.join(self.scratch.name, "again.img")
        card_image.write_raw(self.card, again, TEST_IMAGE_BYTES, TEST_LAYOUT)
        self.assertTrue(filecmp.cmp(self.raw, again, shallow=False))

    def test_an_image_of_a_system_is_the_same_each_time(self):
        time.sleep(SECOND_LATER)
        again = os.path.join(self.scratch.name, "system-again.img")
        card_image.write_raw(self.card, again, TEST_IMAGE_BYTES, TEST_LAYOUT, self.system)
        self.assertTrue(filecmp.cmp(self.system_raw, again, shallow=False))

    def test_an_archive_the_folder_holds_is_not_fetched(self):
        path = os.path.join(self.archives, card_image.ARCHIVE_NAME % SYSTEM)
        self.assertEqual(card_image.fetch_archive(SYSTEM, self.archives), path)

    def test_a_missing_program_is_refused(self):
        with tempfile.TemporaryDirectory() as folder, self.assertRaises(card_image.ImageError):
            card_image.put_system(os.path.join(self.archives, card_image.ARCHIVE_NAME % SYSTEM), SYSTEM, folder,
                                  os.path.join(folder, "card-system"))

    def test_a_program_that_fails_is_refused_with_its_words(self):
        with tempfile.TemporaryDirectory() as folder, self.assertRaisesRegex(card_image.ImageError, "not the archive"):
            card_image.put_system(os.path.join(self.archives, "other.7z"), SYSTEM, folder, self.program)

    def test_each_system_has_its_image_name(self):
        self.assertEqual(card_image.image_name("nextstep-3.3"), "previously-bm-nextstep-3.3.img.xz")

    def test_an_option_it_does_not_know_is_refused_before_anything_is_made(self):
        with tempfile.TemporaryDirectory() as folder:
            images = os.path.join(folder, "images")
            with self.assertRaises(SystemExit) as refused, contextlib.redirect_stderr(io.StringIO()):
                card_image.main(["--help-me", images])
            self.assertEqual(refused.exception.code, USAGE_EXIT)
            self.assertFalse(os.path.exists(images))

    def test_an_empty_card_is_refused(self):
        with tempfile.TemporaryDirectory() as empty, self.assertRaises(card_image.ImageError):
            card_image.write_raw(empty, os.path.join(self.scratch.name, "empty.img"), TEST_IMAGE_BYTES, TEST_LAYOUT)


if __name__ == "__main__":
    unittest.main()

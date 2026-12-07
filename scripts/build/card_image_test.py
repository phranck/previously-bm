#!/usr/bin/env python3
"""Tests of card_image.py: the image's MBR, its FAT32 partition, the FAT that reaches past it, and the files in it,
on a small card of the tests' own, and the release's layout. mtools reads the image back, as it made it.

    python3 scripts/build/card_image_test.py
"""

import filecmp
import lzma
import os
import struct
import tempfile
import time
import unittest

import card_image
import known_systems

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
# The line minfo prints for a FAT32 file system.
FAT32_LINE = 'disk type="FAT32   "'
# The line minfo prints for the volume's label, padded to its 11 characters.
LABEL_LINE = 'disk label="%-11s"' % card_image.VOLUME_LABEL
# The line minfo prints for the partition's start, which the FAT's boot sector records as its hidden sectors.
HIDDEN_LINE = "hidden sectors: %d" % card_image.PARTITION_START_SECTOR
# The system the tests' image of one system names.
SYSTEM = "openstep-4.2"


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
        cls.raw = os.path.join(cls.scratch.name, "card.img")
        card_image.write_raw(cls.card, cls.raw, TEST_IMAGE_BYTES, TEST_LAYOUT)
        cls.image = os.path.join(cls.scratch.name, "card.img.xz")
        card_image.make_image(cls.card, cls.image, TEST_IMAGE_BYTES, TEST_LAYOUT)
        cls.system_raw = os.path.join(cls.scratch.name, "system.img")
        card_image.write_raw(cls.card, cls.system_raw, TEST_IMAGE_BYTES, TEST_LAYOUT, SYSTEM)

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
        copy = os.path.join(self.scratch.name, "copy")
        os.makedirs(copy)
        card_image.mtools(["mcopy", "-i", self.target(), "-s", "-n", "::/*", copy])
        comparison = filecmp.dircmp(self.card, copy)
        self.assertEqual(self.differences(comparison), [])

    def differences(self, comparison, prefix=""):
        """Every path COMPARISON, a filecmp.dircmp, finds on one side only or with another content, below PREFIX."""
        found = [prefix + name for name in comparison.left_only + comparison.right_only + comparison.diff_files]
        _, mismatched, errors = filecmp.cmpfiles(comparison.left, comparison.right, comparison.common_files, shallow=False)
        found.extend(prefix + name for name in mismatched + errors)
        for name, below in comparison.subdirs.items():
            found.extend(self.differences(below, prefix + name + "/"))
        return found

    def test_the_compressed_image_unpacks_to_the_unpacked_one(self):
        with lzma.open(self.image) as unpacked, open(self.raw, "rb") as raw:
            self.assertEqual(unpacked.read(), raw.read())

    def test_the_same_card_makes_the_same_image(self):
        time.sleep(SECOND_LATER)
        again = os.path.join(self.scratch.name, "again.img")
        card_image.write_raw(self.card, again, TEST_IMAGE_BYTES, TEST_LAYOUT)
        self.assertTrue(filecmp.cmp(self.raw, again, shallow=False))

    def test_an_image_of_a_system_names_it_in_its_root(self):
        path = "::/" + known_systems.first_system_file()
        self.assertEqual(card_image.mtools(["mtype", "-i", self.target(self.system_raw), path]), SYSTEM + "\n")
        listing = card_image.mtools(["mdir", "-i", self.target(), "-b", "::/"])
        self.assertNotIn(known_systems.first_system_file(), listing.lower())

    def test_an_image_of_a_system_is_the_same_each_time(self):
        time.sleep(SECOND_LATER)
        again = os.path.join(self.scratch.name, "system-again.img")
        card_image.write_raw(self.card, again, TEST_IMAGE_BYTES, TEST_LAYOUT, SYSTEM)
        self.assertTrue(filecmp.cmp(self.system_raw, again, shallow=False))

    def test_each_system_has_its_image_name(self):
        self.assertEqual(card_image.image_name("nextstep-3.3"), "previously-bm-nextstep-3.3.img.xz")

    def test_an_empty_card_is_refused(self):
        with tempfile.TemporaryDirectory() as empty, self.assertRaises(card_image.ImageError):
            card_image.write_raw(empty, os.path.join(self.scratch.name, "empty.img"), TEST_IMAGE_BYTES, TEST_LAYOUT)


if __name__ == "__main__":
    unittest.main()

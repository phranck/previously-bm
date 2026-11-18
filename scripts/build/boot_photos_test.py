#!/usr/bin/env python3
"""Tests boot_photos.py: the size a photo is kept at, the share of each
source pixel a smaller pixel covers, a photo shrunk by those shares with a
transparent pixel's color kept out of the edge, each photo's constant, and
the header that holds them.

    python3 scripts/build/boot_photos_test.py
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import boot_photos  # noqa: E402

# Opaque white, opaque black, and red without opacity.
WHITE = 0xFFFFFFFF
BLACK = 0xFF000000
CLEAR_RED = 0x00FF0000


class SizeTest(unittest.TestCase):
    """The size a photo is kept at."""

    def test_a_large_photo_shrinks_to_its_longer_side(self):
        self.assertEqual((620, 640), boot_photos.shrunk_size(888, 917))
        self.assertEqual((640, 131), boot_photos.shrunk_size(1631, 333))

    def test_a_small_photo_stays(self):
        self.assertEqual((300, 200), boot_photos.shrunk_size(300, 200))

    def test_no_side_drops_below_one(self):
        self.assertEqual((640, 1), boot_photos.shrunk_size(6400, 1))


class CoverTest(unittest.TestCase):
    """The source pixels each smaller pixel covers."""

    def test_the_shares_of_each_add_up_to_its_width(self):
        for span in boot_photos.covers(5, 3):
            self.assertAlmostEqual(5 / 3, sum(share for _, share in span))

    def test_halving_covers_two_whole_pixels(self):
        self.assertEqual([[(0, 1.0), (1, 1.0)], [(2, 1.0), (3, 1.0)]], boot_photos.covers(4, 2))


class ShrinkTest(unittest.TestCase):
    """A photo shrunk."""

    def test_two_pixels_halved_are_their_mean(self):
        self.assertEqual([0xFF808080], boot_photos.shrink(2, 1, [WHITE, BLACK], 1, 1))

    def test_a_transparent_pixel_keeps_its_color_out(self):
        # White over half the pixel: half opaque, and white, not pink.
        self.assertEqual([0x80FFFFFF], boot_photos.shrink(2, 1, [WHITE, CLEAR_RED], 1, 1))

    def test_a_photo_down_and_across(self):
        shrunk = boot_photos.shrink(2, 2, [WHITE, WHITE, BLACK, BLACK], 1, 1)
        self.assertEqual([0xFF808080], shrunk)

    def test_a_photo_within_its_side_is_kept_as_it_is(self):
        pixels = [WHITE, BLACK]
        self.assertEqual((2, 1, pixels), boot_photos.kept(2, 1, pixels))


class HeaderTest(unittest.TestCase):
    """The constants and the header."""

    def test_each_photo_is_named_after_its_file(self):
        self.assertEqual("kNextcubePhoto", boot_photos.constant_of("nextcube.png"))
        self.assertEqual("kNextstationPhoto", boot_photos.constant_of("nextstation.png"))

    def test_the_header_holds_each_photo_as_a_picture(self):
        text = boot_photos.header({"nextcube.png": (2, 1, [WHITE, BLACK])}, "a test")
        self.assertIn('#include "prvsly_kit_pictures.hpp"', text)
        self.assertIn("inline constexpr std::array<std::uint32_t, 2> kNextcubePhotoPixels{{", text)
        self.assertIn("    0xFFFFFFFFU, 0xFF000000U,", text)
        self.assertIn("inline constexpr Picture kNextcubePhoto{2, 1, kNextcubePhotoPixels};", text)


if __name__ == "__main__":
    unittest.main()

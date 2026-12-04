#!/usr/bin/env python3
"""Tests world_map.py: the map's two colors, the mask of its land, the
zones checked against the map, and the header that holds them.

    python3 scripts/build/world_map_test.py
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import world_map  # noqa: E402

# An opaque sea, an opaque land, a third opaque color and a clear pixel.
SEA = 0xFF3377DD
LAND = 0xFF004400
OTHER = 0xFFFFFFFF
CLEAR = 0x003377DD


class ColorTest(unittest.TestCase):
    """The map's colors."""

    def test_the_top_left_pixel_is_the_sea(self):
        self.assertEqual((0x3377DD, 0x004400), world_map.colors_of([SEA, LAND, SEA]))
        self.assertEqual((0x004400, 0x3377DD), world_map.colors_of([LAND, SEA]))

    def test_a_third_color_is_refused(self):
        with self.assertRaises(world_map.MapError):
            world_map.colors_of([SEA, LAND, OTHER])

    def test_a_clear_pixel_is_refused(self):
        with self.assertRaises(world_map.MapError):
            world_map.colors_of([SEA, LAND, CLEAR])


class MaskTest(unittest.TestCase):
    """The land's mask."""

    def test_each_land_pixel_sets_its_bit_lowest_first(self):
        pixels = [LAND, SEA, SEA, SEA, SEA, SEA, SEA, SEA, SEA, LAND]
        self.assertEqual(bytes([0x01, 0x02]), world_map.land_mask(pixels, 0x004400))


class ZoneTest(unittest.TestCase):
    """The zones against the map."""

    def zone(self, point, band):
        """A zone of zones.json at POINT with BAND."""
        return {"city": "Berlin", "name": "Europe/Berlin", "point": point, "band": band}

    def test_a_zone_on_the_map_and_one_without_a_city_are_kept(self):
        zones = [self.zone([3, 1], [2, 4]), self.zone(None, [0, 4])]
        self.assertEqual(zones, world_map.checked_zones(zones, 8, 2))

    def test_a_city_off_the_map_is_refused(self):
        with self.assertRaises(world_map.MapError):
            world_map.checked_zones([self.zone([8, 0], [0, 4])], 8, 2)

    def test_an_empty_band_is_refused(self):
        with self.assertRaises(world_map.MapError):
            world_map.checked_zones([self.zone([0, 0], [0, 0])], 8, 2)


class HeaderTest(unittest.TestCase):
    """The header."""

    def test_the_header_holds_the_map_and_its_zones(self):
        zones = [{"city": "UTC", "name": "Etc/UTC", "point": None, "band": [6, 4]},
                 {"city": "Berlin", "name": "Europe/Berlin", "point": [3, 1], "band": [2, 4]}]
        text = world_map.header(8, 2, 0x3377DD, 0x004400, bytes([0x01, 0x02]), zones, "a test")
        self.assertIn("inline constexpr int kWorldMapWidth = 8;", text)
        self.assertIn("inline constexpr std::uint32_t kWorldMapLand = 0x004400U;", text)
        self.assertIn("inline constexpr std::array<std::uint8_t, 2> kWorldMapMask{{", text)
        self.assertIn("    0x01, 0x02,", text)
        self.assertIn('{.name = "Etc/UTC", .placed = false, .column = 0, .row = 0, .band_left = 6, .band_width = 4},', text)
        self.assertIn('{.name = "Europe/Berlin", .placed = true, .column = 3, .row = 1, .band_left = 2, .band_width = 4},',
                      text)


if __name__ == "__main__":
    unittest.main()

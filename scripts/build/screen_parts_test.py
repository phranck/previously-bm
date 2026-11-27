#!/usr/bin/env python3
"""Tests of the screen parts generated for the kernel.

    python3 scripts/build/screen_parts_test.py
"""

import contextlib
import io
import os
import re
import tempfile
import unittest
from unittest import mock

import screen_parts


class ScreenPartsTest(unittest.TestCase):
    """The recorded pixels survive conversion and corrupt input is refused."""

    def test_every_rgb565_pixel_round_trips(self):
        """The conversion preserves every value the screenshot can emit."""
        for color in range(0x10000):
            pixel = bytes((((color >> 11) & 31) * 255 // 31,
                           ((color >> 5) & 63) * 255 // 63,
                           (color & 31) * 255 // 31))
            self.assertEqual(screen_parts.rgb565(pixel), color)

    def test_unrepresentable_channel_is_refused(self):
        """A channel outside the screenshot's output is not rounded."""
        with self.assertRaises(screen_parts.PartError):
            screen_parts.rgb565(bytes((1, 0, 0)))

    def test_each_recorded_part_matches_its_declaration(self):
        """The header preserves each part's complete recorded region row by row."""
        entries = screen_parts.screens.load_screens()
        for part in screen_parts.PARTS:
            with self.subTest(part=part.name):
                entry = entries[part.entry]
                width, height, pixels = screen_parts.part_pixels(entry)
                left, top, right, bottom = entry["region"]
                self.assertEqual((width, height), (right - left, bottom - top))
                self.assertEqual(len(pixels), width * height)
                widened = bytes(channel * 255 // maximum
                                for color in pixels
                                for maximum, shift in screen_parts.CHANNELS
                                for channel in [(color >> shift) & maximum])
                recorded = screen_parts.screens.recording(entry["template"])
                self.assertEqual(widened, b"".join(screen_parts.screens.region_rows(recorded, entry["region"])))
                declared = "\n".join(screen_parts.declaration(part, width, height, pixels))
                self.assertIn("%sWidth = %d;" % (part.name, width), declared)
                self.assertIn("%sHeight = %d;" % (part.name, height), declared)
                self.assertIn("std::array<std::uint16_t, %d> %s{{" % (len(pixels), part.name), declared)
                self.assertEqual([int(value, 16) for value in re.findall(r"0x([0-9A-F]{4})", declared)], pixels)

    def test_changed_recording_is_refused(self):
        """An entry whose digest disagrees cannot produce a part."""
        entry = dict(screen_parts.screens.load_screens()[screen_parts.POWER_PANEL], sha1="0" * 40)
        with self.assertRaisesRegex(screen_parts.PartError, "SHA-1"):
            screen_parts.part_pixels(entry)

    def test_command_writes_every_part_once_when_the_input_is_unchanged(self):
        """The header holds every part, and unchanged input keeps the same
        file with the same text, which takes the current time, as
        kit_tokens.write_if_changed() gives it."""
        with tempfile.TemporaryDirectory(prefix="screen-parts-test.") as folder:
            path = os.path.join(folder, "parts.hpp")
            self.assertEqual(screen_parts.main([path]), 0)
            before = os.stat(path)
            with open(path, encoding="utf-8") as output:
                written = output.read()
            for part in screen_parts.PARTS:
                self.assertIn("> %s{{" % part.name, written)
            self.assertEqual(screen_parts.main([path]), 0)
            after = os.stat(path)
            self.assertEqual(before.st_ino, after.st_ino)
            self.assertGreaterEqual(after.st_mtime_ns, before.st_mtime_ns)
            with open(path, encoding="utf-8") as output:
                self.assertEqual(output.read(), written)

    def test_input_error_does_not_replace_an_existing_header(self):
        """A bad recording fails the command and keeps its earlier output."""
        with tempfile.TemporaryDirectory(prefix="screen-parts-test.") as folder:
            path = os.path.join(folder, "parts.hpp")
            with open(path, "w", encoding="utf-8") as output:
                output.write("earlier header\n")
            with mock.patch.object(screen_parts.screens, "recording", side_effect=OSError("missing recording")):
                with contextlib.redirect_stderr(io.StringIO()) as error:
                    self.assertEqual(screen_parts.main([path]), 1)
            self.assertIn("missing recording", error.getvalue())
            with open(path, encoding="utf-8") as output:
                self.assertEqual(output.read(), "earlier header\n")


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of the Power panel template generated for the kernel.

    python3 scripts/build/power_panel_test.py
"""

import contextlib
import io
import os
import re
import tempfile
import unittest
from unittest import mock

import power_panel


class PowerPanelTest(unittest.TestCase):
    """The recorded pixels survive conversion and corrupt input is refused."""

    def test_every_rgb565_pixel_round_trips(self):
        """The conversion preserves every value the screenshot can emit."""
        for color in range(0x10000):
            pixel = bytes((((color >> 11) & 31) * 255 // 31,
                           ((color >> 5) & 63) * 255 // 63,
                           (color & 31) * 255 // 31))
            self.assertEqual(power_panel.rgb565(pixel), color)

    def test_unrepresentable_channel_is_refused(self):
        """A channel outside the screenshot's output is not rounded."""
        with self.assertRaises(power_panel.PanelError):
            power_panel.rgb565(bytes((1, 0, 0)))

    def test_recorded_title_matches_the_generated_header(self):
        """The header preserves the complete recorded region row by row."""
        entry = power_panel.screens.load_screens()[power_panel.POWER_PANEL]
        width, height, pixels = power_panel.title_pixels(entry)
        self.assertEqual((width, height), (68, 30))
        self.assertEqual(len(pixels), width * height)
        widened = bytes(channel * 255 // maximum
                        for color in pixels
                        for maximum, shift in power_panel.CHANNELS
                        for channel in [(color >> shift) & maximum])
        recorded = power_panel.screens.recording(entry["template"])
        self.assertEqual(widened, b"".join(power_panel.screens.region_rows(recorded, entry["region"])))
        header = power_panel.header(width, height, pixels)
        self.assertIn("kPowerPanelTitleWidth = 68;", header)
        self.assertIn("kPowerPanelTitleHeight = 30;", header)
        self.assertIn("std::array<std::uint16_t, 2040>", header)
        self.assertEqual([int(value, 16) for value in re.findall(r"0x([0-9A-F]{4})", header)], pixels)

    def test_changed_recording_is_refused(self):
        """An entry whose digest disagrees cannot produce a template."""
        entry = dict(power_panel.screens.load_screens()[power_panel.POWER_PANEL], sha1="0" * 40)
        with self.assertRaisesRegex(power_panel.PanelError, "SHA-1"):
            power_panel.title_pixels(entry)

    def test_command_writes_once_when_the_input_is_unchanged(self):
        """An unchanged template leaves the header's identity and time alone."""
        with tempfile.TemporaryDirectory(prefix="power-panel-test.") as folder:
            path = os.path.join(folder, "panel.hpp")
            self.assertEqual(power_panel.main([path]), 0)
            before = os.stat(path)
            self.assertEqual(power_panel.main([path]), 0)
            after = os.stat(path)
            self.assertEqual((before.st_ino, before.st_mtime_ns), (after.st_ino, after.st_mtime_ns))

    def test_input_error_does_not_replace_an_existing_header(self):
        """A bad recording fails the command and keeps its earlier output."""
        with tempfile.TemporaryDirectory(prefix="power-panel-test.") as folder:
            path = os.path.join(folder, "panel.hpp")
            with open(path, "w", encoding="utf-8") as output:
                output.write("earlier header\n")
            with mock.patch.object(power_panel.screens, "recording", side_effect=OSError("missing recording")):
                with contextlib.redirect_stderr(io.StringIO()) as error:
                    self.assertEqual(power_panel.main([path]), 1)
            self.assertIn("missing recording", error.getvalue())
            with open(path, encoding="utf-8") as output:
                self.assertEqual(output.read(), "earlier header\n")


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of kit_faces.py: every face is a file of this tree, and the header
holds each face's bytes under its constant.

    python3 scripts/build/kit_faces_test.py
"""

import os
import unittest

import interface_kit
import kit_faces


class FacesTest(unittest.TestCase):
    """Where the faces come from and how they are written."""

    def test_in_the_tree(self):
        """Each face is a file of this tree, where the build reads it."""
        for path in kit_faces.FACES.values():
            self.assertTrue(os.path.isfile(interface_kit.kit_file(path)), path)

    def test_header(self):
        """Each face's bytes under its constant, sixteen a line."""
        text = kit_faces.header({"kHerosRegular": bytes(range(17))}, "a test")
        self.assertIn("/// `texgyreheros-regular.otf`, 17 bytes", text)
        self.assertIn("inline constexpr std::array<std::uint8_t, 17> kHerosRegular{", text)
        self.assertIn("    0x10,\n};", text)


if __name__ == "__main__":
    unittest.main()

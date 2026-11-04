#!/usr/bin/env python3
"""Tests of reading a board's Circle options (circle_options.py) from a
Config.mk of the test's own.

    python3 scripts/gates/circle_options_test.py
"""

import os
import shutil
import tempfile
import unittest

import circle_options

# What circle-stdlib's configure writes, with the defines it was given.
CONFIG = ("RASPPI = 5\nPREFIX = aarch64-none-elf-\n"
          "DEFINE +=  -DARM_ALLOW_MULTI_CORE -DFF_USE_FASTSEEK=1 -DKERNEL_MAX_SIZE=0x3000000\n"
          "AARCH = 64\n")


class OptionsTest(unittest.TestCase):
    """Reads the defines out of a tree with a built board and one without."""

    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="prvsly-options-")
        path = circle_options.config_path("pi5", self.root)
        os.makedirs(os.path.dirname(path))
        with open(path, "w", encoding="utf-8") as config:
            config.write(CONFIG)

    def tearDown(self):
        shutil.rmtree(self.root)

    def test_defines(self):
        self.assertEqual(circle_options.defines("pi5", self.root),
                         ["ARM_ALLOW_MULTI_CORE", "FF_USE_FASTSEEK=1", "KERNEL_MAX_SIZE=0x3000000"])

    def test_predefined(self):
        self.assertEqual(circle_options.predefined("pi5", self.root).splitlines()[1],
                         "PREDEFINED += FF_USE_FASTSEEK=1")

    def test_board_not_built(self):
        with self.assertRaisesRegex(FileNotFoundError, "make pi4"):
            circle_options.defines("pi4", self.root)


if __name__ == "__main__":
    unittest.main()

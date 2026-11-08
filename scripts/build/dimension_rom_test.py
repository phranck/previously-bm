#!/usr/bin/env python3
"""Tests the pinned NeXTdimension ROM and its generated C++ header."""

import os
import tempfile
import unittest

import dimension_rom
import kit_tokens


class DimensionRomTest(unittest.TestCase):
    def test_pinned_rom_and_header(self):
        data = dimension_rom.read_rom()
        self.assertEqual(len(data), dimension_rom.EXPECTED_BYTES)
        header = dimension_rom.source(data)
        self.assertIn(dimension_rom.EXPECTED_SHA256, header)
        self.assertIn("kDimensionRomName", header)
        self.assertEqual(header.count("\n"), len(header.splitlines()))
        with tempfile.TemporaryDirectory() as folder:
            output = os.path.join(folder, "prvsly_dimension_rom.hpp")
            kit_tokens.write_if_changed(output, header)
            with open(output, encoding="utf-8") as generated:
                self.assertEqual(generated.read(), header)

    def test_wrong_size_is_refused(self):
        with tempfile.NamedTemporaryFile() as wrong:
            wrong.write(b"not a ROM")
            wrong.flush()
            with self.assertRaises(dimension_rom.DimensionRomError):
                dimension_rom.read_rom(wrong.name)


if __name__ == "__main__":
    unittest.main()

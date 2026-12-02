#!/usr/bin/env python3
"""Tests of kit_meters.py: the numbers the admin's lamps are drawn by become
constants named after the script's own names, a number written as a whole is
an int and one with a fraction a double, a name the script lacks or declares
twice is refused, and the kit's own scripts hold every name the kernel needs.

    python3 scripts/build/kit_meters_test.py
"""

import unittest

import interface_kit
import kit_meters

SCRIPT = """
// LEDS_IN_A_ROW in a comment is no declaration: const LEDS_IN_A_ROW = 99;
const LEDS_IN_A_ROW = 20;
const LEDS_WARM_FROM = 0.7;
  const INDENTED = 3;
let NOT_CONST = 4;
const TEXT = "five";
"""


class NumbersTest(unittest.TestCase):
    """What a script gives."""

    def test_whole_and_fraction(self):
        """A whole number is an int and one with a fraction a double, each
        named after the script's name."""
        found = kit_meters.numbers(SCRIPT, ["LEDS_IN_A_ROW", "LEDS_WARM_FROM"])
        self.assertEqual(found, {"LEDS_IN_A_ROW": ("int", "20"), "LEDS_WARM_FROM": ("double", "0.7")})

    def test_only_a_declaration_at_a_lines_start(self):
        """A name in a comment, indented, declared with let or holding text
        is not found."""
        for name in ("INDENTED", "NOT_CONST", "TEXT", "MISSING"):
            with self.assertRaises(kit_meters.MeterError, msg=name):
                kit_meters.numbers(SCRIPT, [name])

    def test_declared_twice(self):
        """A name declared twice is refused, whatever the values."""
        with self.assertRaises(kit_meters.MeterError):
            kit_meters.numbers("const ONE = 1;\nconst ONE = 1;\n", ["ONE"])

    def test_constant_name(self):
        """LEDS_IN_A_ROW is kLedsInARow."""
        self.assertEqual(kit_meters.constant_name("LEDS_IN_A_ROW"), "kLedsInARow")
        self.assertEqual(kit_meters.constant_name("LOAD_WARM_SHARE"), "kLoadWarmShare")

    def test_header(self):
        """Each constant with its script and its declaration above it."""
        text = kit_meters.header({"admin/x.js": {"LEDS_IN_A_ROW": ("int", "20")}})
        self.assertIn("/// `const LEDS_IN_A_ROW = 20;` in `admin/x.js`.\ninline constexpr int kLedsInARow = 20;", text)
        self.assertIn("namespace prvsly::kit {", text)


class KitTest(unittest.TestCase):
    """What the kit's scripts, read as the build reads them, hold."""

    def test_every_name_is_there(self):
        """Every name the kernel's lamps need is declared once in its script."""
        for script, names in kit_meters.SCRIPTS.items():
            with open(interface_kit.kit_file(script), encoding="utf-8") as source:
                found = kit_meters.numbers(source.read(), names)
            self.assertEqual(sorted(found), sorted(names))


if __name__ == "__main__":
    unittest.main()

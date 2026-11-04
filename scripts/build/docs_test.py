#!/usr/bin/env python3
"""Tests of docs.py's first page: each layer is introduced by its README,
without the README's heading, before the table of its modules, which names
each module and its headers as code, and a layer without its README is
refused.

    python3 scripts/build/docs_test.py
"""

import os
import tempfile
import unittest

import docs
import depends

INTRODUCTION = "The code that knows no hardware.\n\nIt is tested on the host."


def module(name, summary, interface):
    """A module as depends.py reads it, with only what the first page shows."""
    found = depends.Module(name)
    found.summary = summary
    found.interface = set(interface)
    return found


class MainPageTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = self.folder.name
        os.makedirs(os.path.join(self.root, "core"))
        self.modules = {"core/bits": module("core/bits", "Bit fields of a register word.", ["core/bits/bits.hpp"])}

    def tearDown(self):
        self.folder.cleanup()

    def write_readme(self):
        """The core layer's README, with its heading and INTRODUCTION."""
        with open(os.path.join(self.root, "core", docs.LAYER_README), "w", encoding="utf-8") as readme:
            readme.write("# core\n\n" + INTRODUCTION + "\n")

    def test_the_layer_is_introduced_by_its_readme_before_its_modules(self):
        self.write_readme()
        page = docs.main_page(self.modules, "pi5", "5", self.root)
        self.assertIn("## core {#layer-core}\n\n" + INTRODUCTION + "\n\n| Module |", page)
        self.assertNotIn("# core\n", page)

    def test_a_module_and_its_headers_are_named_as_code(self):
        self.write_readme()
        page = docs.main_page(self.modules, "pi5", "5", self.root)
        self.assertIn("| `core/bits` | Bit fields of a register word. | `bits.hpp` |", page)

    def test_a_layer_without_its_readme_is_refused(self):
        with self.assertRaises(FileNotFoundError):
            docs.main_page(self.modules, "pi5", "5", self.root)


if __name__ == "__main__":
    unittest.main()

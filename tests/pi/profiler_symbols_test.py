#!/usr/bin/env python3
"""Tests of profiler_symbols.py: nm's lines become the kernel's functions,
an address is named by the function it lies in or as itself, a board's ELF
is found in its build folder, and an ELF that is not a test build of the
recording's commit is refused.

    python3 tests/pi/profiler_symbols_test.py

Where a test build's ELF of the Pi 5 is in build/pi5, its symbols are also
read with the toolchain's nm; without it that test is skipped.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import tempfile
import unittest

import testloop
import kernel_build  # noqa: E402,I100 (scripts/build, on the path testloop.py gives it)
import profiler_symbols
from profiler_symbols import Function, SymbolError, SymbolTable

# What nm prints with profiler_symbols.NM_OPTIONS for a kernel of three
# functions, one of them without a size, a symbol of data between them, and
# a local alias of the first function without a size, which gives way to it.
NM_OUTPUT = """\
0000000000080000 T _start
0000000000080100 0000000000000040 T first(int, char)
0000000000080100 t first_alias
0000000000080140 0000000000000010 r some_table
0000000000080200 0000000000000080 W second
0000000000080300 t last_without_size
"""
# The functions parse_nm() makes of NM_OUTPUT.
FUNCTIONS = [Function(0x80000, 0x80100, "_start"), Function(0x80100, 0x80140, "first(int, char)"),
             Function(0x80200, 0x80280, "second"), Function(0x80300, 0x80304, "last_without_size")]
# A commit, another one, and the banner a kernel of the first carries
# (kernel_build.BANNER).
COMMIT = "abc1234"
OTHER_COMMIT = "def5678"
BANNER = b"Previously 0.2.0 (%s, Previous r1234)"
# The ELF of a Pi 5's test build, where the tree has one.
PI5_ELF = os.path.join(testloop.ROOT, "build", "pi5", "previously-pi5.elf")
# A function every kernel has, which the real ELF's symbols must name.
KERNEL_FUNCTION = "m68k_run_mmu040"


class ParseTest(unittest.TestCase):
    """nm's lines become the functions with their extent."""

    def test_functions(self):
        """Code symbols become functions, data does not, a symbol without a
        size reaches to the next function, and an alias without a size gives
        way to the sized symbol at its address."""
        self.assertEqual(profiler_symbols.parse_nm(NM_OUTPUT), FUNCTIONS)


class LookupTest(unittest.TestCase):
    """An address is named by the function it lies in."""

    def setUp(self):
        self.table = SymbolTable(FUNCTIONS)

    def test_inside(self):
        """An address from a function's start to its last byte names it."""
        self.assertEqual(self.table.name_at(0x80100), "first(int, char)")
        self.assertEqual(self.table.name_at(0x8013F), "first(int, char)")
        self.assertEqual(self.table.function_at(0x80250), FUNCTIONS[2])

    def test_outside(self):
        """An address before the first function, after a function's end or
        after the last one lies in none and is named as itself."""
        for address in (0x7FFFC, 0x80140, 0x801FC, 0x80304):
            self.assertIsNone(self.table.function_at(address))
            self.assertEqual(self.table.name_at(address), profiler_symbols.ADDRESS_FORMAT % address)

    def test_kept(self):
        """A second look-up of an address gives the first one's answer."""
        self.assertIs(self.table.function_at(0x80210), self.table.function_at(0x80210))


class ElfTest(unittest.TestCase):
    """A recording is named only with a test build of its own commit."""

    def write(self, content):
        """A file of its own that holds CONTENT; its path."""
        folder = tempfile.TemporaryDirectory(prefix="previously-elf-")
        self.addCleanup(folder.cleanup)
        path = os.path.join(folder.name, "previously-pi5.elf")
        with open(path, "wb") as elf:
            elf.write(content)
        return path

    def test_the_board_names_its_folder(self):
        """A board's ELF lies in its build folder beside its image."""
        self.assertEqual(profiler_symbols.elf_path("Raspberry Pi 5"),
                         os.path.join(testloop.ROOT, "build", "pi5", "previously-pi5.elf"))
        self.assertEqual(profiler_symbols.elf_path("Raspberry Pi 4 Model B"),
                         os.path.join(testloop.ROOT, "build", "pi4", "previously-pi4.elf"))

    def test_test_build_of_the_commit(self):
        """A test build of the recording's commit is taken."""
        path = self.write(BANNER % COMMIT.encode() + kernel_build.TEST_ENDPOINT)
        profiler_symbols.require_recording_elf(path, COMMIT)

    def test_release(self):
        """A release of the right commit is refused."""
        path = self.write(BANNER % COMMIT.encode())
        with self.assertRaisesRegex(SymbolError, "release"):
            profiler_symbols.require_recording_elf(path, COMMIT)

    def test_other_commit(self):
        """A test build of another commit is refused, naming both."""
        path = self.write(BANNER % OTHER_COMMIT.encode() + kernel_build.TEST_ENDPOINT)
        with self.assertRaisesRegex(SymbolError, "%s.*%s" % (OTHER_COMMIT, COMMIT)):
            profiler_symbols.require_recording_elf(path, COMMIT)

    def test_missing(self):
        """An ELF that is not there is refused with how to build it."""
        with self.assertRaisesRegex(SymbolError, "build the test kernel"):
            profiler_symbols.require_recording_elf(os.path.join(tempfile.gettempdir(), "no-such-kernel.elf"), COMMIT)


@unittest.skipUnless(os.path.exists(PI5_ELF), "no ELF of the Pi 5 in build/pi5")
class RealElfTest(unittest.TestCase):
    """The toolchain's nm reads a real kernel's symbols."""

    def test_a_kernel_function_is_named(self):
        """The table names a function every kernel has at its start."""
        table = SymbolTable.of_elf(PI5_ELF)
        found = [function for function in table.functions if function.name == KERNEL_FUNCTION]
        self.assertEqual(len(found), 1)
        self.assertEqual(table.name_at(found[0].start), KERNEL_FUNCTION)


if __name__ == "__main__":
    unittest.main()

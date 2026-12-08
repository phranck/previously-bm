#!/usr/bin/env python3
"""Tests of known_systems.py: the systems and the first-system file as interface/admin-disks/known_systems.hpp names
them, and a header that does not name them.

    python3 scripts/build/known_systems_test.py
"""

import unittest

import known_systems

# A header of the tests' own, with the default system last in its table.
HEADER = '''
inline constexpr std::array<KnownSystem, 2> kKnownSystems{{
    {.identifier = "old-1.0", .name = "Old 1.0", .archive = "Old.7z"},
    {.identifier = "new-2.0", .name = "New 2.0", .archive = "New.7z"},
}};
inline constexpr std::string_view kDefaultSystem = "new-2.0";
inline constexpr std::string_view kFirstSystemFile = "/choice.txt";
'''


class KnownSystemsTest(unittest.TestCase):
    def test_the_default_system_comes_first_then_the_table_in_its_order(self):
        self.assertEqual(known_systems.systems(HEADER), [("new-2.0", "New 2.0"), ("old-1.0", "Old 1.0")])

    def test_the_first_system_file_is_named_without_its_slash(self):
        self.assertEqual(known_systems.first_system_file(HEADER), "choice.txt")

    def test_the_kernels_header_names_six_systems_nextstep_3_3_first(self):
        found = known_systems.systems()
        self.assertEqual(len(found), 6)
        self.assertEqual(found[0], ("nextstep-3.3", "NeXTSTEP 3.3"))
        self.assertEqual(known_systems.first_system_file(), "first-system.txt")

    def test_a_default_the_table_does_not_hold_is_refused(self):
        with self.assertRaises(known_systems.SystemsError):
            known_systems.systems(HEADER.replace('kDefaultSystem = "new-2.0"', 'kDefaultSystem = "gone-3.0"'))

    def test_a_header_without_the_file_is_refused(self):
        with self.assertRaises(known_systems.SystemsError):
            known_systems.first_system_file(HEADER.replace("kFirstSystemFile", "kOther"))


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of known_systems.py: the systems as interface/admin-disks/known_systems.hpp names them, the mirror's address
of an archive as interface/admin-setup/system_fetch.hpp names the mirror, and headers that do not name them.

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
'''
# The sources of the tests' own, the mirror second, as kSystemSources lists them.
SOURCES = '''
inline constexpr std::array<SystemSource, 2> kSystemSources{{
    {.host = {.name = "elsewhere.example", .below = false}, .folder = "items/", .path = SystemPath::kArchive},
    {.host = {.name = "mirror.example", .below = false}, .folder = "files/systems/", .path = SystemPath::kMirror},
}};
'''


class KnownSystemsTest(unittest.TestCase):
    def test_the_default_system_comes_first_then_the_table_in_its_order(self):
        self.assertEqual(known_systems.systems(HEADER), [("new-2.0", "New 2.0"), ("old-1.0", "Old 1.0")])

    def test_an_archive_is_on_the_mirror_under_the_systems_identifier(self):
        self.assertEqual(known_systems.mirror_archive("new-2.0", SOURCES), "https://mirror.example/files/systems/new-2.0.7z")

    def test_the_kernels_header_names_six_systems_nextstep_3_3_first(self):
        found = known_systems.systems()
        self.assertEqual(len(found), 6)
        self.assertEqual(found[0], ("nextstep-3.3", "NeXTSTEP 3.3"))
        self.assertEqual(known_systems.mirror_archive("nextstep-3.3"), "https://previous.li/nextfiles/systems/nextstep-3.3.7z")

    def test_a_default_the_table_does_not_hold_is_refused(self):
        with self.assertRaises(known_systems.SystemsError):
            known_systems.systems(HEADER.replace('kDefaultSystem = "new-2.0"', 'kDefaultSystem = "gone-3.0"'))

    def test_sources_without_the_mirror_are_refused(self):
        with self.assertRaises(known_systems.SystemsError):
            known_systems.mirror_archive("new-2.0", SOURCES.replace("SystemPath::kMirror", "SystemPath::kArchive"))


if __name__ == "__main__":
    unittest.main()

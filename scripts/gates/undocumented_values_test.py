#!/usr/bin/env python3
"""Tests of finding undocumented enumerators, anonymous enums and members of
anonymous types (undocumented_values.py) in XML of the test's own, shaped as
Doxygen writes it.

    python3 scripts/gates/undocumented_values_test.py
"""

import contextlib
import io
import os
import shutil
import tempfile
import unittest

import undocumented_values

# A class with a documented enum, one of whose two enumerators has a comment,
# and an anonymous enum with none, as Doxygen's XML holds them.
CLASS = """<?xml version='1.0' encoding='UTF-8' standalone='no'?>
<doxygen>
  <compounddef kind="class" id="classCore">
    <compoundname>Core</compoundname>
    <sectiondef kind="public-type">
      <memberdef kind="enum" id="classCore_1Mode">
        <name>Mode</name>
        <enumvalue id="classCore_1ModeOff">
          <name>Off</name>
          <briefdescription><para>The core stands still.</para></briefdescription>
          <detaileddescription></detaileddescription>
        </enumvalue>
        <enumvalue id="classCore_1ModeOn">
          <name>On</name>
          <briefdescription>
          </briefdescription>
          <detaileddescription>
          </detaileddescription>
        </enumvalue>
        <briefdescription><para>How the core runs.</para></briefdescription>
        <detaileddescription></detaileddescription>
        <location file="core.hpp" line="12" column="1"/>
      </memberdef>
      <memberdef kind="enum" id="classCore_1anonymous">
        <name>@0</name>
        <enumvalue id="classCore_1anonymousFirst">
          <name>kFirst</name>
          <briefdescription></briefdescription>
          <detaileddescription></detaileddescription>
        </enumvalue>
        <briefdescription></briefdescription>
        <detaileddescription></detaileddescription>
        <location file="core.hpp" line="20" column="3"/>
      </memberdef>
    </sectiondef>
  </compounddef>
</doxygen>
"""

# An anonymous struct with a documented and an undocumented member.
ANONYMOUS_STRUCT = """<?xml version='1.0' encoding='UTF-8' standalone='no'?>
<doxygen>
  <compounddef kind="struct" id="structCore_1_1_0d0">
    <compoundname>Core::@1</compoundname>
    <sectiondef kind="public-attrib">
      <memberdef kind="variable" id="structCore_1_1_0d0_1count">
        <name>count</name>
        <briefdescription><para>How many there are.</para></briefdescription>
        <detaileddescription></detaileddescription>
        <location file="core.hpp" line="30" column="5"/>
      </memberdef>
      <memberdef kind="variable" id="structCore_1_1_0d0_1flags">
        <name>flags</name>
        <briefdescription></briefdescription>
        <detaileddescription></detaileddescription>
        <location file="core.hpp" line="31" column="5"/>
      </memberdef>
    </sectiondef>
  </compounddef>
</doxygen>
"""

# A file whose every value has its comment.
DOCUMENTED = """<?xml version='1.0' encoding='UTF-8' standalone='no'?>
<doxygen>
  <compounddef kind="file" id="clean_8hpp">
    <compoundname>clean.hpp</compoundname>
    <sectiondef kind="enum">
      <memberdef kind="enum" id="clean_8hpp_1Side">
        <name>Side</name>
        <enumvalue id="clean_8hpp_1SideLeft">
          <name>Left</name>
          <briefdescription></briefdescription>
          <detaileddescription><para>The left side.</para></detaileddescription>
        </enumvalue>
        <briefdescription><para>A side.</para></briefdescription>
        <detaileddescription></detaileddescription>
        <location file="clean.hpp" line="5" column="1"/>
      </memberdef>
    </sectiondef>
  </compounddef>
</doxygen>
"""

# What the check finds in `CLASS` and `ANONYMOUS_STRUCT`, in its order.
EXPECTED = [
    ("core.hpp", 12, "the enumerator On of the enum Mode has no comment."),
    ("core.hpp", 20, "an anonymous enum has no comment."),
    ("core.hpp", 20, "the enumerator kFirst of an anonymous enum has no comment."),
    ("core.hpp", 31, "the member flags of an anonymous struct has no comment."),
]


class FindingsTest(unittest.TestCase):
    """Reads a folder of XML files, as the documentation gate writes one."""

    def setUp(self):
        self.folder = tempfile.mkdtemp(prefix="prvsly-values-")

    def tearDown(self):
        shutil.rmtree(self.folder)

    def write(self, name, text):
        """Writes TEXT as the folder's file NAME."""
        with open(os.path.join(self.folder, name), "w", encoding="utf-8") as file:
            file.write(text)

    def test_finds_each_kind(self):
        self.write("class_core.xml", CLASS)
        self.write("struct_core.xml", ANONYMOUS_STRUCT)
        self.assertEqual(undocumented_values.findings(self.folder), EXPECTED)

    def test_names_each_once(self):
        # Doxygen writes a member into its class's file and its header's file too.
        self.write("class_core.xml", CLASS)
        self.write("core_8hpp.xml", CLASS)
        self.assertEqual(len(undocumented_values.findings(self.folder)), 3)

    def test_documented_values_pass(self):
        self.write("clean_8hpp.xml", DOCUMENTED)
        self.write("index.xml", CLASS)
        self.assertEqual(undocumented_values.findings(self.folder), [])

    def test_exit_status(self):
        printed = io.StringIO()
        with contextlib.redirect_stderr(printed):
            self.write("clean_8hpp.xml", DOCUMENTED)
            self.assertEqual(undocumented_values.main([self.folder]), undocumented_values.CLEAN)
            self.write("class_core.xml", CLASS)
            self.assertEqual(undocumented_values.main([self.folder]), undocumented_values.FOUND)
            self.assertEqual(undocumented_values.main([]), undocumented_values.USAGE)
        self.assertIn("core.hpp:12: error: the enumerator On of the enum Mode has no comment.", printed.getvalue())


if __name__ == "__main__":
    unittest.main()

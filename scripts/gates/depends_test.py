#!/usr/bin/env python3
"""Tests of the dependency gate (depends.py) on small trees of its own.

    python3 scripts/gates/depends_test.py

Each test starts from a tree that passes, breaks one rule, and checks that
the gate names that problem and nothing else.
"""

import os
import shutil
import tempfile
import unittest

import depends

# A tree that passes: a core module with its test, the harness, a host
# interface, and a board module that uses both and a file outside the
# modules.
PASSING_TREE = {
    "scripts/build/modules.mk": "PRVSLY_MODULE_ROOTS := core host boards patches tests\n",
    "core/text/module.mk": (
        "MODULES += core/text\n"
        "core/text.interface := core/text/text.hpp\n"
        "core/text.sources := core/text/text.cpp\n"
        "core/text.depends :=\n"
        "core/text.test_depends := core/testing\n"
        "core/text.tests := core/text/text_test\n"),
    "core/text/text.hpp": "int Text();\n",
    "core/text/text.cpp": '#include "core/text/text.hpp"\n#include "core/text/digits.hpp"\n',
    "core/text/digits.hpp": "int Digits();\n",
    "core/text/text_test.cpp": '#include "core/text/text.hpp"\n#include "core/testing/check.hpp"\n',
    "core/testing/module.mk": (
        "MODULES += core/testing\ncore/testing.interface := core/testing/check.hpp\n"
        "core/testing.sources :=\ncore/testing.depends :=\ncore/testing.tests :=\n"),
    "core/testing/check.hpp": "void Check();\n",
    "host/module.mk": "MODULES += host\nhost.interface := host/view.hpp\nhost.sources :=\nhost.depends :=\nhost.tests :=\n",
    "host/view.hpp": "struct View {};\n",
    "boards/pi/kernel/module.mk": (
        "MODULES += boards/pi/kernel\n"
        "boards/pi/kernel.sources := boards/pi/kernel/kernel.cpp\n"
        "boards/pi/kernel.depends := core/text host src/host.h\n"
        "boards/pi/kernel.tests :=\n"),
    "boards/pi/kernel/kernel.cpp": (
        '#include "core/text/text.hpp"\n#include "host/view.hpp"\n#include "src/host.h"\n'
        '#include "prvsly_test_api.h"\n#include <circle/timer.h>\n'),
    "src/host.h": "void host_start(void);\n",
    "src/main.cpp": '#include "core/text/text.hpp"\n#include "local.h"\n',
    "third_party/lib/lib.cpp": '#include "core/text/digits.hpp"\n',
}


class GateTest(unittest.TestCase):
    """Runs the gate on a copy of PASSING_TREE that a test may change."""

    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="prvsly-depends-")
        for path, text in PASSING_TREE.items():
            self.write(path, text)

    def tearDown(self):
        shutil.rmtree(self.root)

    def write(self, path, text):
        """Writes TEXT to PATH in the tree, making its folders."""
        full = os.path.join(self.root, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as output:
            output.write(text)

    def append(self, path, text):
        """Adds TEXT to the end of PATH in the tree."""
        with open(os.path.join(self.root, path), "a", encoding="utf-8") as output:
            output.write(text)

    def replace(self, path, old, new):
        """Replaces OLD with NEW in PATH in the tree."""
        full = os.path.join(self.root, path)
        with open(full, encoding="utf-8") as source:
            text = source.read()
        self.assertIn(old, text)
        with open(full, "w", encoding="utf-8") as output:
            output.write(text.replace(old, new))

    def problems(self):
        """What the gate finds in the tree."""
        return depends.check(self.root)[0]

    def assertOnly(self, *fragments):
        """The gate finds one problem per FRAGMENT, each containing it."""
        found = self.problems()
        self.assertEqual(len(found), len(fragments), found)
        for problem, fragment in zip(sorted(found), sorted(fragments)):
            self.assertIn(fragment, problem)

    def test_passing_tree(self):
        self.assertEqual(self.problems(), [])
        self.assertEqual(depends.check(self.root)[1], 4)

    def test_include_not_declared(self):
        self.append("boards/pi/kernel/kernel.cpp", '#include "core/testing/check.hpp"\n')
        self.assertOnly("boards/pi/kernel: includes core/testing, which its depends doesn't name")

    def test_declared_but_not_included(self):
        self.replace("boards/pi/kernel/module.mk", "core/text host", "core/testing core/text host")
        self.assertOnly("boards/pi/kernel: its depends names core/testing, which it doesn't include")

    def test_outside_file_not_declared(self):
        self.replace("boards/pi/kernel/module.mk", " src/host.h", "")
        self.assertOnly("boards/pi/kernel: includes src/host.h, which its depends doesn't name")

    def test_test_include_not_declared(self):
        self.replace("core/text/module.mk", "core/text.test_depends := core/testing", "core/text.test_depends :=")
        self.assertOnly("core/text: includes core/testing, which its test_depends doesn't name")

    def test_test_depends_not_included(self):
        self.replace("core/text/text_test.cpp", '#include "core/testing/check.hpp"\n', "")
        self.assertOnly("core/text: its test_depends names core/testing, which it doesn't include")

    def test_layer_above(self):
        self.append("core/text/text.cpp", '#include "host/view.hpp"\n')
        self.replace("core/text/module.mk", "core/text.depends :=", "core/text.depends := host")
        self.assertOnly("core/text: depends on host, a layer above core")

    def test_circle(self):
        self.append("core/testing/check.hpp", '#include "core/text/text.hpp"\n')
        self.replace("core/testing/module.mk", "core/testing.depends :=", "core/testing.depends := core/text")
        self.append("core/text/text.cpp", '#include "core/testing/check.hpp"\n')
        self.replace("core/text/module.mk", "core/text.depends :=", "core/text.depends := core/testing")
        self.replace("core/text/module.mk", "core/text.test_depends := core/testing", "core/text.test_depends :=")
        # The board reaches core/text first, so the circle is named from there.
        self.assertOnly("a circle: core/text -> core/testing -> core/text")

    def test_source_not_listed(self):
        self.write("core/text/extra.cpp", '#include "core/text/text.hpp"\n')
        self.assertOnly("core/text: core/text/extra.cpp isn't in its sources")

    def test_listed_source_missing(self):
        os.remove(os.path.join(self.root, "core/text/text.cpp"))
        self.assertOnly("core/text: its sources name core/text/text.cpp, which isn't in its folder")

    def test_test_not_listed(self):
        self.write("core/text/more_test.cpp", '#include "core/text/text.hpp"\n')
        self.assertOnly("core/text: core/text/more_test.cpp isn't among its tests")

    def test_listed_test_missing(self):
        os.remove(os.path.join(self.root, "core/text/text_test.cpp"))
        self.assertOnly("core/text: its tests name core/text/text_test.cpp, which isn't in its folder",
                        "core/text: its test_depends names core/testing, which it doesn't include")

    def test_custom_test_counts(self):
        self.write("tests/circle/module.mk", (
            "MODULES += tests/circle\ntests/circle.sources :=\ntests/circle.depends :=\n"
            "tests/circle.test_depends := core/testing\ntests/circle.tests :=\n"
            "ifdef HOST_TESTS\nCUSTOM_TESTS += tests/circle/heap_test\nendif\n"))
        self.write("tests/circle/heap_test.cpp", '#include "core/testing/check.hpp"\n')
        self.assertEqual(self.problems(), [])

    def test_custom_test_from_another_tests_source(self):
        self.write("tests/circle/module.mk", (
            "MODULES += tests/circle\ntests/circle.sources :=\ntests/circle.depends :=\n"
            "tests/circle.test_depends := core/testing\ntests/circle.tests :=\n"
            "ifdef HOST_TESTS\nCUSTOM_TESTS += tests/circle/read_test tests/circle/read_off_test\n"
            "tests/circle/read_off_test.sources := tests/circle/read_test.cpp\nendif\n"))
        self.write("tests/circle/read_test.cpp", '#include "core/testing/check.hpp"\n')
        self.assertEqual(self.problems(), [])

    def test_include_not_rooted(self):
        self.append("boards/pi/kernel/kernel.cpp", '#include "view.hpp"\n')
        self.assertOnly("boards/pi/kernel/kernel.cpp: #include \"view.hpp\" doesn't name the file from the tree's root")

    def test_circle_header_above_the_boards(self):
        self.append("core/text/text.cpp", "#include <circle/timer.h>\n")
        self.assertOnly("core/text/text.cpp: includes <circle/timer.h>, a header of Circle or mbed TLS, which only boards and tests may include")

    def test_mbedtls_header_above_the_boards(self):
        self.append("core/text/text.cpp", "#include <mbedtls/ssl.h>\n#include <circle-mbedtls/tlssocket.h>\n")
        self.assertEqual(self.problems(), [
            "core/text/text.cpp: includes <mbedtls/ssl.h>, a header of Circle or mbed TLS, which only boards and tests may include",
            "core/text/text.cpp: includes <circle-mbedtls/tlssocket.h>, a header of Circle or mbed TLS, which only boards and tests may include",
        ])

    def test_circle_header_outside_the_modules(self):
        self.append("src/main.cpp", "#  include <circle/sysconfig.h>\n")
        self.assertOnly("src/main.cpp: includes <circle/sysconfig.h>, a header of Circle or mbed TLS, which only boards and tests may include")

    def test_circle_header_in_a_test_of_circle(self):
        self.write("tests/circle/module.mk", (
            "MODULES += tests/circle\ntests/circle.sources :=\ntests/circle.depends :=\n"
            "tests/circle.test_depends := core/testing\ntests/circle.tests :=\n"
            "ifdef HOST_TESTS\nCUSTOM_TESTS += tests/circle/heap_test\nendif\n"))
        self.write("tests/circle/heap_test.cpp", '#include "core/testing/check.hpp"\n#include <circle/alloc.h>\n')
        self.assertEqual(self.problems(), [])

    def test_code_in_no_module(self):
        self.write("core/loose/loose.hpp", "int Loose();\n")
        self.assertOnly("core/loose: code in no module")

    def test_folder_inside_a_module_belongs_to_it(self):
        self.write("core/text/stubs/circle/timer.h", "void Stub();\n")
        self.assertEqual(self.problems(), [])

    def test_private_header_from_another_module(self):
        self.append("boards/pi/kernel/kernel.cpp", '#include "core/text/digits.hpp"\n')
        self.assertOnly("boards/pi/kernel/kernel.cpp: includes core/text/digits.hpp, which core/text keeps private")

    def test_private_header_from_outside_the_modules(self):
        self.append("src/main.cpp", '#include "core/text/digits.hpp"\n')
        self.assertOnly("src/main.cpp: includes core/text/digits.hpp, which core/text keeps private")

    def test_own_test_includes_a_private_header(self):
        self.append("core/text/text_test.cpp", '#include "core/text/digits.hpp"\n')
        self.assertEqual(self.problems(), [])

    def test_interface_header_missing(self):
        self.replace("core/text/module.mk", "core/text.interface := core/text/text.hpp", "core/text.interface := core/text/text.hpp core/text/gone.hpp")
        self.assertOnly("core/text: its interface names core/text/gone.hpp, which isn't a header in its folder")

    def test_root_without_a_layer(self):
        self.replace("scripts/build/modules.mk", "patches", "patches extras")
        self.assertOnly("extras: a module root with no layer in LAYERS")

    def test_summary_is_read(self):
        self.replace("core/text/module.mk", "MODULES += core/text\n",
                     "# core/text: Words and their digits.\n\nMODULES += core/text\n")
        modules = depends.read_modules(self.root, depends.module_roots(self.root))
        self.assertEqual(modules["core/text"].summary, "Words and their digits.")
        self.assertEqual(modules["host"].summary, "")

    def test_no_module_roots(self):
        self.write("scripts/build/modules.mk", "MODULES :=\n")
        found = self.problems()
        self.assertIn("scripts/build/modules.mk lists no PRVSLY_MODULE_ROOTS", found[0])


if __name__ == "__main__":
    unittest.main()

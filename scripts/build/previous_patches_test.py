#!/usr/bin/env python3
"""Tests of the rule scripts/build/previous_library.mk keeps for the patches
in patches/previous/: a patched C file of src/, of its cpu or slirp folder,
and a patched C++ file of its dimension folder are built from the patched
copy, every other file from the export, and a patch that names a header, a
file of another folder or a C++ file outside the dimension folder stops the
build. A copy finds the headers its original finds: no folder that comes
before the original's on the include path has a header of the same name.

    python3 scripts/build/previous_patches_test.py

Each case asks make what it would run (make -n) with fixture patches, in a
build folder of its own, so no source and no build output of the tree is
touched.
"""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
LIBRARY_MAKEFILE = "scripts/build/previous_library.mk"
PREVIOUS_SRC = ROOT / "third_party" / "previous" / "src"
# What previous_library.mk takes from the build that includes it, as the
# desktop's and the kernels' builds give it (emulator/previous/host/module.mk).
INCLUDED_BY_BUILD = ["PREVIOUS_CC=cc", "PREVIOUS_CXX=c++", "PREVIOUS_AR=ar", "PRVSLY_CCACHE=",
                     "PRVSLY_PREVIOUS_INCLUDE=emulator/previous/host/include",
                     "PRVSLY_PREVIOUS_PREFIX=emulator/previous/host/prefix.h"]
# The folders whose patched copies read the headers beside their original
# through the include path.
COPIED_FOLDERS = ("dimension", "cpu")
HEADER_SUFFIXES = (".h", ".hpp")
# The words of make's error for a patch the rule refuses.
REFUSED = "patches/previous may change only"
# make's own variables, which a make this test runs from another make would
# take over, with descriptors of a jobserver it can't reach.
MAKE_ENV = {key: value for key, value in os.environ.items()
            if key not in {"MAKEFLAGS", "MFLAGS", "GNUMAKEFLAGS", "MAKELEVEL"}}


class PatchRuleTest(unittest.TestCase):
    """What the build makes of the patches it is given."""

    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="previously-patches-")
        cls.folder = Path(cls.temporary.name)
        cls.build = cls.folder / "build"

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def patch(self, *paths):
        """A fixture patch that changes each of PATHS, relative to
        third_party/previous; the rule reads only its "+++ b/" lines."""
        diff = self.folder / ("%d.diff" % len(list(self.folder.glob("*.diff"))))
        diff.write_text("".join("--- a/%s\n+++ b/%s\n" % (path, path) for path in paths))
        return diff

    def make(self, patches, *goals):
        """make -n of previous_library.mk with PATCHES for GOALS: its exit
        status and what it printed."""
        command = ["make", "-n", "-f", LIBRARY_MAKEFILE, "B=" + str(self.build),
                   "PREVIOUS_PATCHES=" + " ".join(str(patch) for patch in patches)] + INCLUDED_BY_BUILD + list(goals)
        result = subprocess.run(command, cwd=ROOT, env=MAKE_ENV, text=True, capture_output=True)
        return result.returncode, result.stdout + result.stderr

    def compile_line(self, output, obj):
        """The line of OUTPUT that compiles the object OBJ, split into words."""
        lines = [line for line in output.splitlines() if " -c " in line and " -o %s " % obj in line]
        self.assertEqual(len(lines), 1, output)
        return shlex.split(lines[0])

    def test_patched_files_are_built_from_the_copy(self):
        """Patched files of each folder the rule allows are compiled from the
        copy, with their folder's compiler, and an unpatched neighbor from the
        export."""
        patches = [self.patch("src/dma.c", "src/cpu/memory.c"), self.patch("src/slirp/ntp.c"),
                   self.patch("src/dimension/nd_devs.cpp")]
        expected = {"dma.o": ("cc", "src/dma.c"), "cpu/memory.o": ("cc", "src/cpu/memory.c"),
                    "slirp/ntp.o": ("cc", "src/slirp/ntp.c"), "dimension/nd_devs.o": ("c++", "src/dimension/nd_devs.cpp")}
        objects = {name: "%s/previous/%s" % (self.build, name) for name in list(expected) + ["dimension/nd_mem.o"]}
        status, output = self.make(patches, *objects.values())
        self.assertEqual(status, 0, output)
        for name, (compiler, source) in expected.items():
            words = self.compile_line(output, objects[name])
            self.assertEqual(words[0], compiler, name)
            self.assertEqual(words[-1], "%s/previous-patched/%s" % (self.build, source), name)
        self.assertEqual(self.compile_line(output, objects["dimension/nd_mem.o"])[-1],
                         "third_party/previous/src/dimension/nd_mem.cpp")

    def test_patches_elsewhere_are_refused(self):
        """A header, a file of a deeper or another folder, and a C++ file
        outside the dimension folder each stop the build."""
        for path in ["src/dimension/nd_nbic.hpp", "src/dimension/extra/nd_devs.cpp", "src/includes/configuration.h",
                     "src/cpu/extra/memory.c", "src/NextBus.cpp", "src/dimension/nd_devs.c", "src/m68000.h"]:
            with self.subTest(path=path):
                status, output = self.make([self.patch(path)])
                self.assertNotEqual(status, 0, output)
                self.assertIn(REFUSED, output)

    def test_copies_read_the_headers_their_originals_read(self):
        """No folder before a copied folder on the include path, nor the
        tree's root, which quoted includes search first, has a header of the
        same name as one beside the originals."""
        obj = "%s/previous/dimension/nd_devs.o" % self.build
        status, output = self.make([self.patch("src/dimension/nd_devs.cpp")], obj)
        self.assertEqual(status, 0, output)
        words = self.compile_line(output, obj)
        quoted = [words[index + 1] for index, word in enumerate(words[:-1]) if word == "-iquote"]
        searched = quoted + [words[index + 1] for index, word in enumerate(words[:-1]) if word == "-I"]
        for folder in COPIED_FOLDERS:
            original = "third_party/previous/src/" + folder
            self.assertIn(original, searched)
            before = searched[:searched.index(original)]
            headers = [name for name in os.listdir(PREVIOUS_SRC / folder) if name.endswith(HEADER_SUFFIXES)]
            shadowed = [os.path.join(earlier, name) for earlier in before for name in headers
                        if (ROOT / earlier / name).is_file()]
            self.assertEqual(shadowed, [], "headers a copy of %s/ would read instead of its original's" % folder)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of the rules for the patches in patches/previous/
(scripts/build/previous_patches.mk and scripts/build/previous_library.mk):
a patched C file of src/, of its cpu or slirp folder, and a patched C++ file
of its dimension folder are built from the patched copy, every other file
from the export, and a patch that names a header outside the cpu folder, a
file of another folder or a C++ file outside the dimension folder stops the
build. A patched header of the cpu folder is read by every file: the sources
beside it that include it are built from the copy, and every other file
finds it first on its include path. A copy finds the
headers its original finds: no folder that comes before the original's on
the include path has a header of the same name. Every patched copy, the
library's and each one a host test compiles, follows the patches it is
given: a patch taken away is gone from it at the next build.

    python3 scripts/build/previous_patches_test.py

The cases of the rule ask make what it would run (make -n) with fixture
patches. The cases of the copies have make build them from fixture patches.
Each case works in a folder of its own, so no source and no build output of
the tree is touched.
"""

import difflib
import os
import re
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

import make_environment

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
# The header of the cpu folder the case of a patched header patches, and a
# line of a source that includes it.
PATCHED_HEADER = "cpummu.h"
INCLUDES_PATCHED_HEADER = re.compile(r'^\s*#\s*include\s*"cpummu\.h"', re.M)
# The environment of the makes this test runs, without a parent make's own
# variables (make_environment.py).
MAKE_ENV = make_environment.without_parent_make()
# The makefile of the host tests, whose module.mk files compile single
# patched files of Previous.
HOST_TESTS_MAKEFILE = "scripts/build/host_tests.mk"
# The file of src/ the library's copy is tested with, the folder of that
# copy in the build's folder, and the file whose time says when the copy
# was made (PREVIOUS_PATCHED_STAMP).
LIBRARY_COPY_SOURCE = "dma.c"
LIBRARY_COPY_FOLDER = "previous-patched"
LIBRARY_COPY_MADE = LIBRARY_COPY_FOLDER + "/.patched"
# Each file of src/ a host test compiles from a patched copy, and where that
# copy lies in the host tests' build folder (emulator/previous/host/module.mk,
# emulator/previous/network/module.mk).
HOST_TEST_COPIES = {
    "scsi.c": "emulator/previous/host/previous/src/scsi.c",
    "file.c": "emulator/previous/host/file-write/src/file.c",
    "slirp/slirp.c": "emulator/previous/network/previous/src/slirp/slirp.c",
    "slirp/rpc/xdr.c": "emulator/previous/network/xdr/src/slirp/rpc/xdr.c",
}
# Where the two fixture patches of one file put their lines: after this many
# lines of the original. Their hunks lie apart, so each applies after the
# other.
KEPT_AFTER = 0
REMOVED_AFTER = 20
# Previous's sources are read and the fixture patches written byte for byte:
# latin-1 maps each byte to one character and back.
SOURCE_ENCODING = "latin-1"
# How far back the test moves the times of the files it owns between two
# builds. make 3.81 compares whole seconds, so a stamp written in the second
# the copy was made in would not count as newer than the copy.
EARLIER_NS = 2_000_000_000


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


    def test_a_patched_cpu_header_is_read_by_every_file(self):
        """A patched header of the cpu folder: the copy holds it and every C
        source of that folder that includes it, each of those is built from
        the copy, a source of the folder that does not include it is built
        from the export, and a source of another folder finds the copy's cpu
        folder right before the original's on its include path."""
        objects = {name: "%s/previous/%s" % (self.build, name) for name in ("cpu/newcpu.o", "cpu/memory.o", "m68000.o")}
        status, output = self.make([self.patch("src/cpu/" + PATCHED_HEADER)], *objects.values())
        self.assertEqual(status, 0, output)
        copy = "%s/previous-patched/src" % self.build
        copied = next(line for line in output.splitlines() if "for file in " in line)
        copied = copied.split("for file in ", 1)[1].split(";", 1)[0].split()
        including = sorted("cpu/" + source.name for source in (PREVIOUS_SRC / "cpu").glob("*.c")
                           if INCLUDES_PATCHED_HEADER.search(source.read_text(encoding=SOURCE_ENCODING)))
        self.assertIn("cpu/newcpu.c", including)
        self.assertEqual(sorted(copied), sorted(including + ["cpu/" + PATCHED_HEADER]))
        self.assertEqual(self.compile_line(output, objects["cpu/newcpu.o"])[-1], copy + "/cpu/newcpu.c")
        self.assertEqual(self.compile_line(output, objects["cpu/memory.o"])[-1], "third_party/previous/src/cpu/memory.c")
        words = self.compile_line(output, objects["m68000.o"])
        self.assertEqual(words[-1], "third_party/previous/src/m68000.c")
        searched = [words[index + 1] for index, word in enumerate(words[:-1]) if word == "-I"]
        self.assertEqual(searched.index(copy + "/cpu") + 1, searched.index("third_party/previous/src/cpu"))

    def test_a_cpu_header_another_header_includes_is_refused(self):
        """A header of the cpu folder that another header there includes
        (readcpu.h, which newcpu.h includes) stops the build, since that
        header would go on reading the original beside it."""
        status, output = self.make([self.patch("src/cpu/readcpu.h")])
        self.assertNotEqual(status, 0, output)
        self.assertIn(REFUSED, output)
        self.assertIn("cpu/newcpu.h", output)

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


class PatchedCopyTest(unittest.TestCase):
    """Each copy the build patches follows the patches it is given. A patch
    taken away is gone from the copy at the next build, though no file that
    is left is newer than the copy, and an unchanged set of patches leaves
    the copy as it is."""

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="previously-copies-")
        self.addCleanup(self.temporary.cleanup)
        self.folder = Path(self.temporary.name)

    def marked(self, source, name, after):
        """A patch NAME.diff in the test's folder that adds a line naming
        NAME to SOURCE of third_party/previous/src after its line AFTER:
        the patch's path and that line."""
        original = (PREVIOUS_SRC / source).read_text(encoding=SOURCE_ENCODING).splitlines(keepends=True)
        line = "/* %s */\n" % name
        changed = original[:after] + [line] + original[after:]
        diff = self.folder / (name + ".diff")
        diff.write_text("".join(difflib.unified_diff(original, changed, "a/src/" + source, "b/src/" + source)),
                        encoding=SOURCE_ENCODING)
        return diff, line

    def earlier(self):
        """Moves the time of every file the test owns EARLIER_NS back,
        keeping their order, so what the next build writes is newer than
        all of them."""
        for owned in self.folder.rglob("*"):
            if owned.is_file():
                times = owned.stat()
                os.utime(owned, ns=(times.st_atime_ns, times.st_mtime_ns - EARLIER_NS))

    def build(self, makefile, settings, patches, goals):
        """make -f MAKEFILE of GOALS with the SETTINGS given and PATCHES as
        PREVIOUS_PATCHES, which has to succeed."""
        command = (["make", "-f", makefile, "PREVIOUS_PATCHES=" + " ".join(str(patch) for patch in patches)]
                   + settings + goals)
        result = subprocess.run(command, cwd=ROOT, env=MAKE_ENV, text=True, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def assert_copies_follow(self, makefile, settings, goals, copies):
        """Builds GOALS three times: with two patches of each file in
        COPIES, a dict from a file of src/ to the path of its copy, then
        with the first patch of each alone, then with those again. Each
        copy has both patches' lines after the first build and only the
        first patch's after the second, and the third leaves it as it is."""
        kept = {source: self.marked(source, "kept-" + source.replace("/", "-"), KEPT_AFTER) for source in copies}
        removed = {source: self.marked(source, "removed-" + source.replace("/", "-"), REMOVED_AFTER)
                   for source in copies}
        self.build(makefile, settings, [kept[source][0] for source in copies]
                   + [removed[source][0] for source in copies], goals)
        for source, copy in copies.items():
            text = copy.read_text(encoding=SOURCE_ENCODING)
            self.assertIn(kept[source][1], text, source)
            self.assertIn(removed[source][1], text, source)
        self.earlier()
        self.build(makefile, settings, [kept[source][0] for source in copies], goals)
        for source, copy in copies.items():
            text = copy.read_text(encoding=SOURCE_ENCODING)
            self.assertIn(kept[source][1], text, source)
            self.assertNotIn(removed[source][1], text, "%s keeps the change of a patch taken away" % source)
        self.earlier()
        made = {source: copy.stat().st_mtime_ns for source, copy in copies.items()}
        self.build(makefile, settings, [kept[source][0] for source in copies], goals)
        self.assertEqual({source: copy.stat().st_mtime_ns for source, copy in copies.items()}, made,
                         "an unchanged set of patches makes no copy again")

    def test_the_library_copy_follows_its_patches(self):
        """The copy the kernels and the desktop build their patched files
        from (scripts/build/previous_library.mk)."""
        build = self.folder / "build"
        self.assert_copies_follow(LIBRARY_MAKEFILE, ["B=" + str(build)] + INCLUDED_BY_BUILD,
                                  [str(build / LIBRARY_COPY_MADE)],
                                  {LIBRARY_COPY_SOURCE: build / LIBRARY_COPY_FOLDER / "src" / LIBRARY_COPY_SOURCE})

    def test_the_host_test_copies_follow_their_patches(self):
        """The copies the host tests compile a single patched file from."""
        out = self.folder / "host"
        copies = {source: out / copy for source, copy in HOST_TEST_COPIES.items()}
        self.assert_copies_follow(HOST_TESTS_MAKEFILE, ["OUT=" + str(out)], [str(copy) for copy in copies.values()],
                                  copies)


if __name__ == "__main__":
    unittest.main()

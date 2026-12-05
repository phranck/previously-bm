#!/usr/bin/env python3
"""Tests of previous_sources.py: its reading of CMake's set(), if() and
else(), add_library() and add_custom_command(), and, on the Previous the
tree pins, that every source of the folders it reads is built, replaced by
the port, or one Previous's own build leaves out too, and that every folder
Previous's build adds is read or left out with a reason. A new file or
folder of a new revision of Previous fails here until it is accounted for.

    python3 scripts/build/previous_sources_test.py
"""

import os
import tempfile
import unittest

import previous_sources

# Previous's sources its own CMake files build nowhere, by folder: a copy of
# file.c under the name Hatari gives it, the CPU core's generators, which are
# built for the computer doing the build, its native FPU, which the CMake
# files leave for SoftFloat, and an older NFS server in slirp/nfs/.
NOT_BUILT_BY_PREVIOUS = {
    "": {"filename.c"},
    "cpu": {"build68k.c", "gencpu.c", "fpp_native.c"},
    "slirp": {"nfs/"},
}

FIXTURE = """
set(PARTS a.c b.c)  # a comment (with parentheses)
if(ENABLE_DSP_EMU)
    set(EXTRA dsp.c)
elseif(NOT ENABLE_DSP_EMU)
    set(EXTRA wrong.c)
else()
    set(EXTRA wrong.c)
endif()
if(WIN32)
    set(PARTS ${PARTS} win.c)
endif(WIN32)
add_library(Lib STATIC ${PARTS} ${EXTRA}
            header.h main.c)
add_custom_command(OUTPUT one.c two.c
    COMMAND ${CMAKE_CURRENT_BINARY_DIR}/gencpu
    DEPENDS gencpu)
add_subdirectory(cpu)
"""


class ReadingTest(unittest.TestCase):
    """What the reader takes from a CMake file."""

    def setUp(self):
        self.cmake = previous_sources.CMakeFile(FIXTURE)

    def test_branches(self):
        """An option on takes its branch and no other; one off takes none."""
        self.assertEqual(self.cmake.variables["EXTRA"], ["dsp.c"])
        self.assertEqual(self.cmake.variables["PARTS"], ["a.c", "b.c"])

    def test_library(self):
        """A library's files, the variables expanded, without its keywords."""
        self.assertEqual(self.cmake.libraries["Lib"], ["a.c", "b.c", "dsp.c", "header.h", "main.c"])

    def test_outputs_and_folders(self):
        """A custom command's outputs by its program, and the folders added."""
        self.assertEqual(self.cmake.outputs["gencpu"], ["one.c", "two.c"])
        self.assertEqual(self.cmake.subdirectories, ["cpu"])

    def test_sources(self):
        """Only C and C++ files, without those the port replaces."""
        self.assertEqual(previous_sources.sources(["a.c", "header.h", "main.c", "NextBus.cpp", "b.cpp"]), ["a.c", "NextBus.cpp", "b.cpp"])

    def test_options_from_config(self):
        """The ENABLE_ options config.h defines as 1 are on, nothing else."""
        with tempfile.NamedTemporaryFile("w", suffix=".h", delete=False) as config:
            config.write("#define ENABLE_ON 1\n#define ENABLE_OFF 0\n#define HAVE_THING 1\n"
                         "/* #define ENABLE_COMMENTED 1 */\n#undef ENABLE_TRACING\n")
        try:
            self.assertEqual(previous_sources.on_options(config.name), {"ENABLE_ON"})
        finally:
            os.remove(config.name)
        self.assertIn("ENABLE_DSP_EMU", previous_sources.OPTIONS, "the tree's config.h emulates the DSP")


class PreviousTest(unittest.TestCase):
    """The lists on the Previous the tree pins."""

    def setUp(self):
        self.lists = previous_sources.lists()

    def test_every_source_accounted_for(self):
        """Every C and C++ file of the folders read is built, replaced, or
        left out by Previous's own build too."""
        built_by_folder = {
            "": self.lists["PREVIOUS_CORE_SRCS"],
            "cpu": self.lists["PREVIOUS_CPU_SRCS"] + self.lists["PREVIOUS_CPUGEN_SRCS"] + self.lists["PREVIOUS_CPUDEFS_SRC"],
            "softfloat": self.lists["PREVIOUS_SOFTFLOAT_SRCS"],
            "dsp": self.lists["PREVIOUS_DSP_SRCS"],
            "debug": self.lists["PREVIOUS_DEBUG_SRCS"],
            "slirp": self.lists["PREVIOUS_SLIRP_SRCS"],
            "dimension": self.lists["PREVIOUS_DIMENSION_SRCS"],
        }
        missed = []
        for folder, built in built_by_folder.items():
            accounted = set(built) | set(previous_sources.REPLACED.get(folder, {}))
            accounted |= NOT_BUILT_BY_PREVIOUS.get(folder, set())
            base = os.path.join(previous_sources.PREVIOUS_SRC, folder)
            for directory, _, names in os.walk(base):
                relative = os.path.relpath(directory, base)
                if folder == "" and relative != ".":
                    continue  # the subfolders have lists of their own
                for name in names:
                    path = name if relative == "." else os.path.join(relative, name)
                    left_out_folder = any(path.startswith(entry) for entry in accounted if entry.endswith("/"))
                    if previous_sources.SOURCE.match(name) and path not in accounted and not left_out_folder:
                        missed.append(os.path.join(folder, path))
        self.assertEqual(missed, [], "sources neither built, replaced nor left out by Previous")

    def test_every_folder_accounted_for(self):
        """Every folder Previous's build adds is read or left out with a reason."""
        top = previous_sources.read(os.path.join(previous_sources.PREVIOUS_SRC, "CMakeLists.txt"))
        known = set(previous_sources.READ_FOLDERS) | set(previous_sources.LEFT_OUT_FOLDERS)
        self.assertEqual([folder for folder in top.subdirectories if folder not in known], [])

    def test_every_list_has_sources(self):
        """No list comes out empty, as a CMake file read wrongly would make it."""
        self.assertEqual([name for name, files in self.lists.items() if not files], [])

    def test_dimension_contains_only_permitted_board_sources(self):
        """The board builds without SDL or Previous's noncommercial i860 files."""
        self.assertEqual(self.lists["PREVIOUS_DIMENSION_SRCS"],
                         ["dimension.cpp", "nd_mem.cpp", "nd_nbic.cpp", "nd_devs.cpp", "nd_vio.cpp", "nd_rom.cpp"])


if __name__ == "__main__":
    unittest.main()

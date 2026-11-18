#!/usr/bin/env python3
"""Tests of release_inputs.py: the files a goal is built from are read from
make, and only those of them that are not committed, and submodules off
their pins, are problems. An untracked file that no goal reads is none.

    python3 scripts/build/release_inputs_test.py

Each case builds a fixture repository of its own in a temporary folder,
with a makefile that finds its sources with a wildcard, as module.mk files
and the kernel's makefile find theirs, so nothing of the tree is touched.
"""

import os
import subprocess
import tempfile
import unittest

import make_environment
import release_inputs

# The fixture's makefile: its goal, in build/ as every build's, is made from
# every C file in src/, which a wildcard finds, and from a header named by
# its absolute path, as the compiler's dependency files name headers. It
# reads local.mk where there is one, as the kernel's makefile reads every
# module.mk it finds.
FIXTURE_MAKEFILE = """\
build/app: $(wildcard src/*.c) $(CURDIR)/include/settings.h
\tmkdir -p $(dir $@) && cat $^ > $@
-include local.mk
"""
# The fixture's goal, which its makefile builds by default.
GOAL = "build/app"
# The files of the fixture's first commit and their text.
COMMITTED = {
    "Makefile": FIXTURE_MAKEFILE,
    "src/first.c": "int first;\n",
    "include/settings.h": "#define SETTING 1\n",
    ".gitignore": "*.generated.c\n",
}
# A source the wildcard finds that is not committed, and a note no goal reads.
UNTRACKED_SOURCE = "src/second.c"
UNRELATED_NOTE = "notes.md"
# A source the wildcard finds that .gitignore leaves out of git.
IGNORED_SOURCE = "src/third.generated.c"
# A makefile the fixture's makefile reads where it is there.
LOCAL_MAKEFILE = "local.mk"
# The folder of the fixture's submodule, and the file of its commits.
SUBMODULE = "lib"
SUBMODULE_FILE = "lib.c"


def git(folder, *arguments):
    """Runs git ARGUMENTS in FOLDER, quietly, with an author of its own, and
    with local folders allowed as a submodule's source."""
    subprocess.run(["git", "-C", folder, "-c", "user.name=Test", "-c", "user.email=test@example.invalid",
                    "-c", "protocol.file.allow=always"] + list(arguments), check=True, capture_output=True)


def write(folder, name, text):
    """Writes TEXT to the file NAME in FOLDER, making its folders."""
    path = os.path.join(folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as file:
        file.write(text)


class FixtureTest(unittest.TestCase):
    """A fixture repository with COMMITTED in its first commit."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="previously-release-inputs-")
        self.addCleanup(temporary.cleanup)
        self.root = os.path.realpath(temporary.name)
        git(self.root, "init", "--quiet")
        for name, text in COMMITTED.items():
            write(self.root, name, text)
        git(self.root, "add", ".")
        git(self.root, "commit", "--quiet", "-m", "First")
        self.environment = make_environment.without_parent_make()

    def built_inputs(self):
        """Builds the fixture's goal and gives what goal_inputs() finds it is
        built from, once it found the goal up to date."""
        subprocess.run(["make", "--no-print-directory", "-s", GOAL], cwd=self.root, env=self.environment,
                       check=True, capture_output=True)
        inputs, current = release_inputs.goal_inputs(self.root, [], self.environment)
        self.assertTrue(current)
        return inputs

    def problems(self):
        """What uncommitted() and unpinned() find in the fixture, once its goal
        is built."""
        checked_out = release_inputs.submodules(self.root)
        return (release_inputs.unpinned(self.root, checked_out)
                + release_inputs.uncommitted(self.root, self.built_inputs(), checked_out))


class InputsTest(FixtureTest):
    def test_the_inputs_come_from_make(self):
        """The goal's prerequisites, the one found by its absolute path too,
        and the makefile are the inputs, and nothing else is."""
        self.assertEqual(self.built_inputs(), {"Makefile", "src/first.c", "include/settings.h"})

    def test_a_committed_tree_has_no_problem(self):
        self.assertEqual(self.problems(), [])

    def test_only_an_untracked_input_blocks(self):
        """An untracked source the wildcard finds is a problem, and an
        untracked note beside it is none."""
        write(self.root, UNTRACKED_SOURCE, "int second;\n")
        write(self.root, UNRELATED_NOTE, "A note.\n")
        self.assertEqual(self.problems(), [release_inputs.NOT_COMMITTED % UNTRACKED_SOURCE])

    def test_an_ignored_input_blocks(self):
        """A source .gitignore leaves out is not committed either."""
        write(self.root, IGNORED_SOURCE, "int third;\n")
        self.assertEqual(self.problems(), [release_inputs.NOT_COMMITTED % IGNORED_SOURCE])

    def test_a_changed_input_blocks(self):
        write(self.root, "src/first.c", "int first = 2;\n")
        self.assertEqual(self.problems(), [release_inputs.CHANGED % "src/first.c"])

    def test_an_untracked_makefile_it_reads_blocks(self):
        """A makefile make reads is an input, as each module.mk is."""
        write(self.root, LOCAL_MAKEFILE, "# Read by the fixture's makefile.\n")
        self.assertEqual(self.problems(), [release_inputs.NOT_COMMITTED % LOCAL_MAKEFILE])

    def test_a_goal_make_cannot_read_is_unknown(self):
        with self.assertRaises(release_inputs.InputsUnknown):
            release_inputs.goal_inputs(self.root, ["-f", "missing.mk"], self.environment)


class SubmoduleTest(FixtureTest):
    def setUp(self):
        super().setUp()
        library = tempfile.TemporaryDirectory(prefix="previously-release-library-")
        self.addCleanup(library.cleanup)
        self.library = os.path.realpath(library.name)
        git(self.library, "init", "--quiet")
        write(self.library, SUBMODULE_FILE, "int library;\n")
        git(self.library, "add", ".")
        git(self.library, "commit", "--quiet", "-m", "Library")
        git(self.root, "submodule", "--quiet", "add", self.library, SUBMODULE)
        git(self.root, "commit", "--quiet", "-m", "Library added")

    def test_a_pinned_submodule_has_no_problem(self):
        self.assertEqual(self.problems(), [])

    def test_a_submodule_off_its_pin_blocks(self):
        """A commit checked out in the submodule that its parent does not pin
        is a problem, though the submodule's files are no input."""
        folder = os.path.join(self.root, SUBMODULE)
        write(folder, SUBMODULE_FILE, "int library = 2;\n")
        git(folder, "commit", "--quiet", "-a", "-m", "Not pinned")
        found = self.problems()
        self.assertEqual(len(found), 1)
        self.assertTrue(found[0].startswith(SUBMODULE + " is checked out at"), found)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Test of `make submodules`: in a clone with no submodule checked out it
clones the submodules the build uses, each at the revision its parent pins,
and none of circle-stdlib's others.

    python3 scripts/build/submodules_test.py

The fixture is a repository made of this tree's files as they are, committed
files, changes and new files alike, with the submodules pinned as this tree's
index pins them and none checked out, which is what a clone leaves. Git's
`url.<folder>.insteadOf` sends each address .gitmodules names to the
submodule's checkout in this tree, so nothing is fetched from the network,
and a local clone shares the objects. The test is skipped where this tree
lacks a checkout the build uses, which `make submodules` makes.
"""

import os
import shutil
import subprocess
import tempfile
import unittest

import make_environment

ROOT = os.path.realpath(os.path.join(os.path.dirname(__file__), "..", ".."))
# circle-stdlib's folder, which holds the submodules the build reads.
STDLIB = "third_party/circle-stdlib"
# The mode the index gives a submodule's entry (a gitlink).
GITLINK_MODE = "160000"
# The markers `git submodule status` puts before a submodule's commit: a
# submodule not initialized, and one at the revision its parent pins.
NOT_CLONED = "-"
AT_PIN = " "
# circle-stdlib's submodules that nothing in this tree builds or reads, which
# make submodules leaves uncloned (issue 681), each from circle-stdlib on.
UNUSED = ["libs/circle/addon/lvgl/lvgl", "libs/mongoose", "libs/json", "libs/doctest"]
# The submodule the test moves off its pin, and what it moves it to: the
# revision before the pinned one.
MOVED = "third_party/zlib"
MOVED_TO = "HEAD~1"
# The author of the fixture's commit.
AUTHOR = {"GIT_AUTHOR_NAME": "Test", "GIT_AUTHOR_EMAIL": "test@example.invalid",
          "GIT_COMMITTER_NAME": "Test", "GIT_COMMITTER_EMAIL": "test@example.invalid"}


def git(folder, *arguments, environment=None):
    """The output of git ARGUMENTS run in FOLDER, with ENVIRONMENT (this
    process's, without a parent make's) as its environment."""
    return subprocess.run(["git", "-C", folder] + list(arguments), check=True, capture_output=True, text=True,
                          env=environment or make_environment.without_parent_make()).stdout


def submodule_entries(repository):
    """The (path, url) of each submodule the .gitmodules of the repository in
    the folder REPOSITORY names, none where it has no such file."""
    if not os.path.exists(os.path.join(repository, ".gitmodules")):
        return []
    listing = git(repository, "config", "--file", ".gitmodules", "--get-regexp", r"^submodule\..*\.(path|url)$")
    values = {}
    for line in listing.splitlines():
        key, value = line.split(" ", 1)
        name, attribute = key[len("submodule."):].rsplit(".", 1)
        values.setdefault(name, {})[attribute] = value
    return [(entry["path"], entry["url"]) for entry in values.values()]


def checkouts(repository, found=None):
    """The folder of each submodule checked out in the repository in the
    folder REPOSITORY, or in one of its submodules, by the address
    .gitmodules gives it, as a dict."""
    found = {} if found is None else found
    for path, url in submodule_entries(repository):
        folder = os.path.join(repository, path)
        if os.path.exists(os.path.join(folder, ".git")):
            found[url] = folder
            checkouts(folder, found)
    return found


def local_environment(sources):
    """The environment of a git that takes each address in SOURCES, a dict
    from an address to a folder, from that folder, and may clone local
    folders. Its configuration comes through GIT_CONFIG_COUNT, so a git that
    a git starts, as it does for each submodule, reads it too."""
    settings = [("protocol.file.allow", "always")]
    settings += [("url.%s.insteadOf" % folder, url) for url, folder in sources.items()]
    environment = dict(make_environment.without_parent_make(), GIT_CONFIG_COUNT=str(len(settings)), **AUTHOR)
    for index, (key, value) in enumerate(settings):
        environment["GIT_CONFIG_KEY_%d" % index] = key
        environment["GIT_CONFIG_VALUE_%d" % index] = value
    return environment


def stdlib_submodules():
    """The submodules of circle-stdlib the build uses, which make names
    print-stdlib-submodules."""
    return subprocess.run(["make", "-s", "print-stdlib-submodules"], cwd=ROOT, check=True, capture_output=True,
                          text=True, env=make_environment.without_parent_make()).stdout.split()


def make_fixture(folder):
    """Makes in FOLDER a repository of this tree's files, as they are now,
    with every submodule pinned as this tree's index pins it, and its folder
    empty, as a clone leaves it."""
    entries = git(ROOT, "ls-files", "--stage", "-z").split("\0")
    gitlinks = []
    for entry in filter(None, entries):
        description, path = entry.split("\t", 1)
        mode, revision, _ = description.split(" ")
        if mode == GITLINK_MODE:
            gitlinks.append((revision, path))
    files = git(ROOT, "ls-files", "--cached", "--others", "--exclude-standard", "-z").split("\0")
    for path in filter(None, files):
        source = os.path.join(ROOT, path)
        if os.path.isdir(source) or not os.path.lexists(source):
            continue
        os.makedirs(os.path.dirname(os.path.join(folder, path)), exist_ok=True)
        shutil.copy2(source, os.path.join(folder, path), follow_symlinks=False)
    git(folder, "init", "--quiet")
    git(folder, "add", "--all")
    for revision, path in gitlinks:
        git(folder, "update-index", "--add", "--cacheinfo", "%s,%s,%s" % (GITLINK_MODE, revision, path))
        os.makedirs(os.path.join(folder, path), exist_ok=True)
    git(folder, "commit", "--quiet", "-m", "Fixture", environment=dict(make_environment.without_parent_make(), **AUTHOR))


def status(folder):
    """What `git submodule status --recursive` says in FOLDER, as a dict from
    each submodule's path, from FOLDER on, to its marker."""
    found = {}
    for line in git(folder, "submodule", "status", "--recursive").splitlines():
        found[line[1:].split()[1]] = line[0]
    return found


class SubmodulesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """Makes the fixture once and runs make submodules in it, which takes
        the longest, and the cases below read what it left."""
        cls.sources = checkouts(ROOT)
        cls.used_stdlib = stdlib_submodules()
        cls.top_level = [path for path, _ in submodule_entries(ROOT)]
        cls.used = cls.top_level + [STDLIB + "/" + path for path in cls.used_stdlib]
        missing = [path for path in cls.used if not os.path.exists(os.path.join(ROOT, path, ".git"))]
        if missing:
            raise unittest.SkipTest("run make submodules first, which checks out " + ", ".join(missing))
        temporary = tempfile.TemporaryDirectory(prefix="previously-submodules-")
        cls.addClassCleanup(temporary.cleanup)
        cls.folder = os.path.join(temporary.name, "clone")
        os.mkdir(cls.folder)
        cls.environment = local_environment(cls.sources)
        make_fixture(cls.folder)
        cls.before = status(cls.folder)
        cls.make_submodules()

    @classmethod
    def make_submodules(cls):
        """Runs make submodules in the fixture, which has to succeed without
        a git error: make reads the submodules' revisions while it reads the
        Makefile, before any of them is cloned."""
        result = subprocess.run(["make", "submodules"], cwd=cls.folder, env=cls.environment, text=True,
                                capture_output=True)
        assert result.returncode == 0, result.stdout + result.stderr
        assert "fatal" not in result.stderr, result.stderr

    def test_a_clone_starts_with_no_submodule(self):
        """The fixture is what a clone leaves, so the test starts from a
        tree in which no submodule is checked out."""
        self.assertEqual(set(self.before.values()), {NOT_CLONED})

    def test_the_submodules_the_build_uses_are_cloned_at_their_pins(self):
        """Every one of this repository's and the ones circle-stdlib's
        configure and build read are checked out at the revision their
        parent pins, and no other is."""
        after = status(self.folder)
        checked_out = {path for path, marker in after.items() if marker == AT_PIN}
        self.assertEqual(checked_out, set(self.used), after)
        self.assertEqual({marker for marker in after.values()} - {AT_PIN, NOT_CLONED}, set(), after)

    def test_the_four_the_build_does_not_use_stay_uncloned(self):
        after = status(self.folder)
        for path in UNUSED:
            folder = os.path.join(STDLIB, path)
            self.assertEqual(after.get(folder), NOT_CLONED, folder)
            self.assertFalse(os.path.exists(os.path.join(self.folder, folder, ".git")), folder)
            self.assertEqual(os.listdir(os.path.join(self.folder, folder)), [], folder)

    def test_a_second_run_puts_a_moved_submodule_back_and_clones_nothing_more(self):
        """A submodule checked out at another revision is at its pin again
        after make submodules, and the submodules left uncloned still are."""
        moved = os.path.join(self.folder, MOVED)
        git(moved, "checkout", "--quiet", MOVED_TO)
        self.assertEqual(status(self.folder)[MOVED], "+")
        self.make_submodules()
        after = status(self.folder)
        self.assertEqual(after[MOVED], AT_PIN)
        self.assertEqual({path for path, marker in after.items() if marker == AT_PIN}, set(self.used), after)


if __name__ == "__main__":
    unittest.main()

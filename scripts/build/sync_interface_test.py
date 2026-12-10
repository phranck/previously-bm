#!/usr/bin/env python3
"""Tests of sync_interface.py: what is taken from the source, what is recorded, what is removed, and that the tree is what its manifest says.

    python3 scripts/build/sync_interface_test.py
"""

import os
import subprocess
import tempfile
import unittest

import interface_kit
import sync_interface

# A folder the module mirrors, and a file in it, for the source repository the tests make.
FOLDER = "design"
FILE = "design/kit/a.css"
OTHER_FILE = "design/kit/b.css"
SINGLE_FILE = "admin/build_web.py"
# The identity a commit in a test repository is made with.
GIT_IDENTITY = ("-c", "user.name=test", "-c", "user.email=test@example.invalid")


def git(folder, *arguments):
    """Runs git in FOLDER and returns what it printed."""
    return subprocess.run(["git", *GIT_IDENTITY, "-C", folder, *arguments], capture_output=True, text=True, check=True).stdout.strip()


def commit_files(folder, files):
    """Writes FILES, a dict from path to text, into the git repository FOLDER and commits them."""
    for path, text in files.items():
        full = os.path.join(folder, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as target:
            target.write(text)
    git(folder, "add", "-A")
    git(folder, "commit", "-q", "-m", "files")


class SyncTest(unittest.TestCase):
    """A source repository and a tree, both made for the test."""

    def setUp(self):
        """Makes the source with two mirrored files and one that is not, and an empty tree."""
        self.directory = tempfile.TemporaryDirectory()
        self.source = os.path.join(self.directory.name, "source")
        self.tree = os.path.join(self.directory.name, "tree")
        os.makedirs(self.tree)
        git(self.directory.name, "init", "-q", "-b", "main", self.source)
        # git archive refuses a path the source lacks, so every mirrored path has a file.
        files = {"%s/placeholder.txt" % folder: folder for folder in sync_interface.MIRRORED_FOLDERS}
        files.update({path: path for path in sync_interface.MIRRORED_FILES})
        files.update({FILE: "one", OTHER_FILE: "two", SINGLE_FILE: "print()", "README.md": "not mirrored"})
        commit_files(self.source, files)
        self.mirrored = sorted(path for path in files if path != "README.md")

    def tearDown(self):
        """Removes the folders the test made."""
        self.directory.cleanup()

    def run_sync(self):
        """Takes the source's main into the tree and returns (written, removed)."""
        commit, files = sync_interface.read_source(self.source, "main", fetch=False)
        return sync_interface.sync(self.tree, commit, "main", files)

    def test_fetches_the_newest_main_and_leaves_the_clone_as_it_is(self):
        """A clone whose own main is behind gives the remote's newest main, and its main stays where it was."""
        clone = os.path.join(self.directory.name, "clone")
        git(self.directory.name, "clone", "-q", self.source, clone)
        behind = git(clone, "rev-parse", "main")
        commit_files(self.source, {FILE: "newer"})
        commit, files = sync_interface.read_source(clone, "main")
        self.assertEqual(git(self.source, "rev-parse", "main"), commit)
        self.assertEqual(b"newer", files[FILE][0])
        self.assertEqual(behind, git(clone, "rev-parse", "main"))

    def test_takes_the_mirrored_files_and_nothing_else(self):
        """The folders and files the module names are written, and README.md is not."""
        written, removed = self.run_sync()
        self.assertEqual([], removed)
        self.assertEqual(sorted(self.mirrored + [sync_interface.MANIFEST]), sorted(written))
        self.assertFalse(os.path.exists(os.path.join(self.tree, "README.md")))

    def test_records_the_commit_and_the_digests(self):
        """The manifest names the commit and gives the SHA-256 of each file."""
        self.run_sync()
        source, digests = sync_interface.read_manifest(self.tree)
        self.assertEqual("source %s main %s" % (sync_interface.SOURCE_REPOSITORY, git(self.source, "rev-parse", "main")), source)
        self.assertEqual(sync_interface.sha256_hex(b"one"), digests[FILE])

    def test_a_second_run_writes_nothing(self):
        """Files that would not change are left as they are."""
        self.run_sync()
        self.assertEqual(([], []), self.run_sync())

    def test_removes_what_the_source_dropped_and_only_that(self):
        """A file the manifest listed and the source lost goes, a file nobody listed stays."""
        self.run_sync()
        stranger = os.path.join(self.tree, FOLDER, "mine.txt")
        with open(stranger, "w", encoding="utf-8") as target:
            target.write("mine")
        git(self.source, "rm", "-q", OTHER_FILE)
        git(self.source, "commit", "-q", "-m", "drop")
        written, removed = self.run_sync()
        self.assertEqual([OTHER_FILE], removed)
        self.assertFalse(os.path.exists(os.path.join(self.tree, OTHER_FILE)))
        self.assertTrue(os.path.exists(stranger))
        self.assertEqual([sync_interface.MANIFEST], written)

    def test_check_passes_on_a_fresh_copy(self):
        """A tree just taken from the source has no differences."""
        self.run_sync()
        self.assertEqual([], sync_interface.check(self.tree))

    def test_check_names_an_edited_file(self):
        """A mirrored file changed by hand differs from its digest."""
        self.run_sync()
        with open(os.path.join(self.tree, FILE), "a", encoding="utf-8") as target:
            target.write("!")
        self.assertEqual(["%s differs from the digest in %s" % (FILE, sync_interface.MANIFEST)], sync_interface.check(self.tree))

    def test_check_names_a_missing_and_an_unlisted_file(self):
        """A listed file that is gone, and a file in a mirrored folder with no entry."""
        self.run_sync()
        os.remove(os.path.join(self.tree, OTHER_FILE))
        with open(os.path.join(self.tree, FOLDER, "extra.txt"), "w", encoding="utf-8") as target:
            target.write("extra")
        self.assertEqual(["%s is missing" % OTHER_FILE, "%s/extra.txt has no entry in %s" % (FOLDER, sync_interface.MANIFEST)],
                         sync_interface.check(self.tree))

    def test_check_ignores_what_python_and_node_write(self):
        """A __pycache__ folder in a mirrored folder is not an unlisted file."""
        self.run_sync()
        cache = os.path.join(self.tree, FOLDER, "__pycache__")
        os.makedirs(cache)
        with open(os.path.join(cache, "x.pyc"), "wb") as target:
            target.write(b"x")
        self.assertEqual([], sync_interface.check(self.tree))

    def test_a_source_that_cannot_be_read_is_an_error(self):
        """A reference the clone does not have raises SyncError."""
        with self.assertRaises(sync_interface.SyncError):
            sync_interface.read_source(self.source, "no-such-branch", fetch=False)

    def test_an_executable_stays_executable(self):
        """The executable bit of a file in the source is kept."""
        full = os.path.join(self.source, SINGLE_FILE)
        os.chmod(full, 0o755)
        git(self.source, "add", "-A")
        git(self.source, "commit", "-q", "-m", "mode")
        self.run_sync()
        self.assertTrue(os.access(os.path.join(self.tree, SINGLE_FILE), os.X_OK))


class ArgumentsTest(unittest.TestCase):
    """Where the sync looks for the clone."""

    def test_the_default_clone_is_previously_linux_beside_the_tree(self):
        """Without `--from` and PRVSLY_INTERFACE_CLONE, the clone is the folder previously-linux beside this tree."""
        saved = os.environ.pop("PRVSLY_INTERFACE_CLONE", None)
        try:
            options = sync_interface.parse_arguments([])
        finally:
            if saved is not None:
                os.environ["PRVSLY_INTERFACE_CLONE"] = saved
        self.assertEqual(os.path.join(interface_kit.ROOT, "..", "previously-linux"), options.clone)


class TreeTest(unittest.TestCase):
    """The tree this test runs in."""

    def test_the_tree_is_what_its_manifest_says(self):
        """Every mirrored file has the digest recorded when it was taken from phranck/previously;
        change the interface there and run `make sync-interface`."""
        self.assertEqual([], sync_interface.check(interface_kit.ROOT))


if __name__ == "__main__":
    unittest.main()

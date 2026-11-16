#!/usr/bin/env python3
"""Tests of evidence.py and of coverage.py's use of it: a declared source
counts as tested elsewhere only where its test's artifact passed, holds its
scenario and ran the source as it is now; a missing, stale, mismatched or
failed artifact leaves it unproven. The declarations name single files with
a known test and a scenario, and the gate fails a source without one and a
declaration of a source a host test runs.

    python3 scripts/gates/evidence_test.py

Each case works in a fixture repository of its own in a temporary folder.
"""

import os
import subprocess
import tempfile
import unittest

import coverage
import evidence

# The fixture's declared source, its text, and the text it is changed to.
SOURCE = "boards/raspberry-pi/storage/card.cpp"
SOURCE_TEXT = "int card;\n"
CHANGED_TEXT = "int card = 2;\n"
# Its declaration: run by either Pi's test build in the scenario "deploy".
DECLARATIONS = "%s  pi  deploy  the card through Circle's FatFs\n" % SOURCE
SCENARIO = "deploy"
OTHER_SCENARIO = "workspace"


def git(folder, *arguments):
    """Runs git ARGUMENTS in FOLDER, quietly, with an author of its own."""
    subprocess.run(["git", "-C", folder, "-c", "user.name=Test", "-c", "user.email=test@example.invalid"]
                   + list(arguments), check=True, capture_output=True)


class Fixture(unittest.TestCase):
    """A fixture repository with SOURCE committed and declared."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="previously-evidence-")
        self.addCleanup(temporary.cleanup)
        self.root = os.path.realpath(temporary.name)
        self.write(SOURCE, SOURCE_TEXT)
        self.write("coverage_exempt.txt", DECLARATIONS)
        git(self.root, "init", "--quiet")
        git(self.root, "add", ".")
        git(self.root, "commit", "--quiet", "-m", "First")
        self.commit = subprocess.run(["git", "-C", self.root, "rev-parse", "HEAD"], check=True, capture_output=True,
                                     text=True).stdout.strip()
        self.declarations = evidence.read_declarations(os.path.join(self.root, "coverage_exempt.txt"))

    def write(self, name, text):
        """Writes TEXT to the fixture's file NAME, making its folders."""
        path = os.path.join(self.root, name)
        os.makedirs(os.path.dirname(path) or self.root, exist_ok=True)
        with open(path, "w", encoding="utf-8") as file:
            file.write(text)

    def record(self, test=evidence.PI5, scenarios=(SCENARIO,), passed=True):
        """Records an artifact of TEST for the fixture's commit, with the
        blobs of its declared sources there."""
        paths = evidence.declared_for(test, self.declarations)
        evidence.record(test, self.commit, scenarios, passed, evidence.committed_blobs(paths, self.commit, self.root),
                        self.root)

    def verdict(self):
        """The verdict on SOURCE as the gate reaches it."""
        artifacts = {test: evidence.read_artifact(test, self.root) for test in evidence.ARTIFACT_TESTS}
        blob = evidence.working_blobs([SOURCE], self.root).get(SOURCE)
        return evidence.verdict(self.declarations[SOURCE], artifacts, blob)


class EvidenceTest(Fixture):
    def test_a_passed_artifact_of_the_source_as_it_is_proves_it(self):
        self.record()
        self.assertEqual(self.verdict(), evidence.EVIDENCED)

    def test_either_pi_proves_a_source_declared_for_both(self):
        self.record(test=evidence.PI4)
        self.assertEqual(self.verdict(), evidence.EVIDENCED)

    def test_without_an_artifact_it_is_missing(self):
        self.assertEqual(self.verdict(), evidence.MISSING)

    def test_a_source_changed_since_is_stale(self):
        self.record()
        self.write(SOURCE, CHANGED_TEXT)
        self.assertEqual(self.verdict(), evidence.STALE)

    def test_a_failed_run_proves_nothing(self):
        self.record(passed=False)
        self.assertEqual(self.verdict(), evidence.FAILED)

    def test_an_artifact_without_the_scenario_is_mismatched(self):
        self.record(scenarios=(OTHER_SCENARIO,))
        self.assertEqual(self.verdict(), evidence.MISMATCHED)

    def test_an_artifact_of_another_test_is_mismatched(self):
        """An artifact whose content names another test than its file, or
        another layout, proves nothing."""
        self.record()
        path = evidence.artifact_path(evidence.PI5, self.root)
        with open(path, encoding="utf-8") as artifact:
            text = artifact.read()
        with open(path, "w", encoding="utf-8") as artifact:
            artifact.write(text.replace('"test": "pi5"', '"test": "desktop"'))
        self.assertEqual(self.verdict(), evidence.MISMATCHED)
        with open(path, "w", encoding="utf-8") as artifact:
            artifact.write("not JSON")
        self.assertEqual(self.verdict(), evidence.MISMATCHED)

    def test_an_artifact_without_the_source_is_mismatched(self):
        evidence.record(evidence.PI5, self.commit, (SCENARIO,), True, {}, self.root)
        self.assertEqual(self.verdict(), evidence.MISMATCHED)

    def test_the_best_artifact_of_either_pi_counts(self):
        """A stale artifact of one Pi does not hide a current one of the
        other."""
        self.record(test=evidence.PI4, passed=False)
        self.record(test=evidence.PI5)
        self.assertEqual(self.verdict(), evidence.EVIDENCED)

    def test_the_working_tree_is_recorded_as_it_is(self):
        """A runner that builds from the working tree records its content,
        which proves the source until it changes again."""
        self.write(SOURCE, CHANGED_TEXT)
        paths = evidence.declared_for(evidence.PI5, self.declarations)
        evidence.record(evidence.PI5, self.commit, (SCENARIO,), True, evidence.working_blobs(paths, self.root),
                        self.root)
        self.assertEqual(self.verdict(), evidence.EVIDENCED)


class GateTest(Fixture):
    """What coverage.py makes of the declarations and the sources no host
    test runs."""

    def test_every_source_and_declaration_has_its_verdict(self):
        """An undeclared source fails, a declaration of a source a host test
        runs or of no module's source fails, and a declared source without
        an artifact is unproven."""
        undeclared = "boards/raspberry-pi/storage/other.cpp"
        tested = "core/text/utf8.cpp"
        declarations = dict(self.declarations)
        declarations[tested] = evidence.Declaration(tested, evidence.ANY_PI, SCENARIO, "")
        declarations["gone.cpp"] = evidence.Declaration("gone.cpp", evidence.ANY_PI, SCENARIO, "")
        found = coverage.external_verdicts({SOURCE, undeclared}, {SOURCE, undeclared, tested}, declarations, self.root)
        self.assertEqual([(verdict, path) for verdict, path, _ in found],
                         [(evidence.MISSING, SOURCE), (coverage.UNDECLARED, undeclared),
                          (coverage.HOST_TESTED, tested), (coverage.NO_SOURCE, "gone.cpp")])
        self.assertEqual([verdict in coverage.FAILING for verdict, _, _ in found], [False, True, True, True])

    def test_an_evidenced_source_is_reported_as_such(self):
        self.record()
        found = coverage.external_verdicts({SOURCE}, {SOURCE}, self.declarations, self.root)
        self.assertEqual(found, [(evidence.EVIDENCED, SOURCE, self.declarations[SOURCE])])
        self.assertIn("evidenced", coverage.external_line(*found[0]))


class DeclarationTest(unittest.TestCase):
    def read(self, text):
        """The declarations in TEXT."""
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False, encoding="utf-8") as listing:
            listing.write(text)
        self.addCleanup(os.unlink, listing.name)
        return evidence.read_declarations(listing.name)

    def test_a_declaration_names_its_test_scenario_and_reason(self):
        declaration = self.read("# A comment.\n\n" + DECLARATIONS)[SOURCE]
        self.assertEqual((declaration.test, declaration.scenario, declaration.reason),
                         (evidence.ANY_PI, SCENARIO, "the card through Circle's FatFs"))

    def test_a_folder_an_unknown_test_or_no_scenario_is_refused(self):
        for line in ("boards/raspberry-pi/  pi  deploy  a folder\n", SOURCE + "  ci  deploy  no such test\n",
                     SOURCE + "  pi\n", DECLARATIONS + DECLARATIONS):
            with self.subTest(line=line), self.assertRaises(evidence.DeclarationError):
                self.read(line)


if __name__ == "__main__":
    unittest.main()

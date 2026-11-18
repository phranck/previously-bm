#!/usr/bin/env python3
"""The evidence that a test outside the host tests ran a source of ours.

    import evidence
    evidence.read_declarations()                      # coverage_exempt.txt
    evidence.record(test, commit, scenarios, passed)  # by a runner, once done
    evidence.verdict(declaration, artifacts, blob)    # by the coverage gate

A module's source that no host test runs is declared in coverage_exempt.txt
beside this script, with the test that runs it and the scenario of that test
which does. The tests are the desktop simulator's (tests/desktop/run.py,
DESKTOP) and a test build on a Pi 4 or a Pi 5 (tests/pi/testloop.py run,
PI4 and PI5, or ANY_PI for either).

Each runner writes an artifact into build/evidence/ once it is done: a JSON
file named after its test, which holds

    format     ARTIFACT_FORMAT, the layout below
    test       the test that ran, as the declarations name it
    commit     the commit the tested build was made from, version.commit()'s
    outcome    PASSED where every check of the run held, FAILED otherwise
    scenarios  the scenarios whose checks all held
    files      each source declared for the test, with the git blob id of
               the content that was built and run

The coverage gate counts a declared source as tested elsewhere only where an
artifact of its test passed, holds its scenario, and ran the content the
source has now (EVIDENCED). Otherwise the source is unproven: its artifact
is MISSING, STALE (the source changed since), MISMATCHED (of another test or
layout, without the scenario or without the source) or FAILED. A line can
claim nothing more than that its test ran the scenario: no external test
measures which lines it ran.

Only Python's standard library is needed (docs/adr/0008).
"""

import dataclasses
import json
import os
import subprocess

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DECLARATIONS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "coverage_exempt.txt")
# Where the runners write their artifacts, relative to the tree's root.
EVIDENCE_FOLDER = os.path.join("build", "evidence")
ARTIFACT_SUFFIX = ".json"
# The layout of an artifact this module writes and reads. An artifact of
# another layout is MISMATCHED.
ARTIFACT_FORMAT = 1
# The tests: the desktop simulator's, a test build on a Pi 4 and on a Pi 5,
# and either Pi, which only a declaration names.
DESKTOP = "desktop"
PI4 = "pi4"
PI5 = "pi5"
ANY_PI = "pi"
# The tests that write an artifact, and the artifacts each test a declaration
# names can be proven by.
ARTIFACT_TESTS = (DESKTOP, PI4, PI5)
ARTIFACTS_OF = {DESKTOP: (DESKTOP,), PI4: (PI4,), PI5: (PI5,), ANY_PI: (PI4, PI5)}
# An artifact's outcomes.
PASSED = "passed"
FAILED_RUN = "failed"
# The verdicts on a declared source, from best to worst.
EVIDENCED = "evidenced"
MISMATCHED = "mismatched"
STALE = "stale"
FAILED = "failed"
MISSING = "missing"
VERDICT_ORDER = (EVIDENCED, STALE, FAILED, MISMATCHED, MISSING)
# What starts a comment in the declarations, and how many words a
# declaration has before its reason: the path, the test and the scenario.
COMMENT = "#"
DECLARATION_WORDS = 3


class DeclarationError(Exception):
    """A line of the declarations that names no single file, an unknown
    test or no scenario. The message names the line."""


@dataclasses.dataclass(frozen=True)
class Declaration:
    """A source of ours that no host test runs: its PATH relative to the
    tree's root, the TEST that runs it (a key of ARTIFACTS_OF), the SCENARIO
    of that test which does, and the REASON in words for people."""

    path: str
    test: str
    scenario: str
    reason: str


def read_declarations(path=DECLARATIONS):
    """The declarations in the file at PATH, by their source's path. A line
    is a source's path, its test, its scenario and the reason; COMMENT
    starts a comment. Raises DeclarationError for a folder, an unknown test,
    a line without a scenario, or a path declared twice."""
    found = {}
    with open(path, encoding="utf-8") as listing:
        for number, line in enumerate(listing, 1):
            words = line.split(COMMENT, 1)[0].split(None, DECLARATION_WORDS)
            if not words:
                continue
            where = "%s:%d" % (os.path.basename(path), number)
            if len(words) < DECLARATION_WORDS or words[0].endswith("/") or words[1] not in ARTIFACTS_OF:
                raise DeclarationError("%s: a source, %s and a scenario are needed" % (where, " or ".join(ARTIFACTS_OF)))
            if words[0] in found:
                raise DeclarationError("%s: %s is declared twice" % (where, words[0]))
            reason = words[DECLARATION_WORDS].strip() if len(words) > DECLARATION_WORDS else ""
            found[words[0]] = Declaration(words[0], words[1], words[2], reason)
    return found


def artifact_path(test, root=ROOT):
    """The path of TEST's artifact in the tree at ROOT."""
    return os.path.join(root, EVIDENCE_FOLDER, test + ARTIFACT_SUFFIX)


def read_artifact(test, root=ROOT):
    """TEST's artifact in the tree at ROOT, as a dict, or None where there
    is none. An artifact that is no JSON object is an empty dict, which
    verdict() finds MISMATCHED."""
    try:
        with open(artifact_path(test, root), encoding="utf-8") as artifact:
            content = json.load(artifact)
    except FileNotFoundError:
        return None
    except (OSError, ValueError):
        return {}
    return content if isinstance(content, dict) else {}


def git_output(root, *arguments):
    """What git prints for ARGUMENTS in ROOT. Raises
    subprocess.CalledProcessError where git fails."""
    return subprocess.run(["git", "-C", root, *arguments], capture_output=True, text=True, check=True).stdout


def working_blobs(paths, root=ROOT):
    """The git blob id of each of PATHS, relative to ROOT, as the file has
    it now, by path; a path without a file is left out."""
    present = [path for path in paths if os.path.isfile(os.path.join(root, path))]
    if not present:
        return {}
    return dict(zip(present, git_output(root, "hash-object", "--", *present).split()))


def committed_blobs(paths, commit, root=ROOT):
    """The git blob id of each of PATHS, relative to ROOT, in COMMIT, by
    path; a path COMMIT has no file of is left out."""
    if not paths:
        return {}
    found = {}
    for line in git_output(root, "ls-tree", "-z", commit, "--", *paths).split("\0"):
        fields, _, path = line.partition("\t")
        if path:
            found[path] = fields.split()[2]
    return found


def declared_for(test, declarations):
    """The paths of DECLARATIONS that an artifact of TEST can prove."""
    return sorted(path for path, declaration in declarations.items() if test in ARTIFACTS_OF[declaration.test])


def record(test, commit, scenarios, passed, blobs, root=ROOT):
    """Writes TEST's artifact into the tree at ROOT: a run of the build of
    COMMIT that PASSED or not, whose SCENARIOS held, and which built and ran
    BLOBS, a dict from each declared source's path to its blob id. Returns
    the artifact's path."""
    path = artifact_path(test, root)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    artifact = {"format": ARTIFACT_FORMAT, "test": test, "commit": commit,
                "outcome": PASSED if passed else FAILED_RUN, "scenarios": sorted(scenarios), "files": blobs}
    written = path + ".new"
    with open(written, "w", encoding="utf-8") as output:
        json.dump(artifact, output, indent=2, sort_keys=True)
        output.write("\n")
    os.replace(written, path)
    return path


def artifact_verdict(artifact, test, declaration, blob):
    """What ARTIFACT, TEST's as read_artifact() gives it, says of
    DECLARATION, whose source's blob id is BLOB now (None without a file)."""
    if artifact is None:
        return MISSING
    if artifact.get("format") != ARTIFACT_FORMAT or artifact.get("test") != test:
        return MISMATCHED
    if artifact.get("outcome") != PASSED:
        return FAILED
    files = artifact.get("files")
    scenarios = artifact.get("scenarios")
    if not isinstance(files, dict) or not isinstance(scenarios, list) or declaration.scenario not in scenarios \
            or declaration.path not in files:
        return MISMATCHED
    return EVIDENCED if blob is not None and files[declaration.path] == blob else STALE


def verdict(declaration, artifacts, blob):
    """The verdict on DECLARATION: the best of what the artifacts of its
    test (ARTIFACTS_OF) say of it, by VERDICT_ORDER. ARTIFACTS maps each
    test to its artifact as read_artifact() gives it, and BLOB is the
    source's blob id now."""
    found = [artifact_verdict(artifacts.get(test), test, declaration, blob) for test in ARTIFACTS_OF[declaration.test]]
    return min(found, key=VERDICT_ORDER.index)

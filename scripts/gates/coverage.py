#!/usr/bin/env python3
"""The coverage gate: how much of our code the host tests run.

    scripts/gates/coverage.py [--minimum PERCENT]

builds the host tests instrumented for clang's source-based coverage
(scripts/build/host_tests.mk with COVERAGE=1, into build/host-coverage/),
runs them, and reports the lines each of our modules' sources and headers
ran. A file of ours that a host test runs fails below the minimum, 90 % of
its lines. A module's source that no host test runs fails too, unless
coverage_exempt.txt beside this script declares the test that runs it
instead, on the Pi or in the desktop simulator, and the scenario of that
test which does. A declaration of a source a host test runs, or of no
module's source, fails as well.

Each declared source is then evidenced or unproven (evidence.py): evidenced
only where the artifact its test left in build/evidence/ passed, holds its
scenario, and ran the source as it is now. The report totals the lines the
host tests ran, the sources evidenced elsewhere and the sources unproven.
An unproven source does not fail the gate, because the tests on the Pi and
in the desktop simulator are not part of make check, and a run of them is
what proves it. It never counts as tested, though, and the last line says
how many there are.

The coverage tools have to match the compiler that built the tests: Xcode's
through xcrun on macOS, llvm-profdata and llvm-cov on the PATH elsewhere.

Only Python's standard library is needed (docs/adr/0008).
"""

import argparse
import collections
import json
import os
import shutil
import subprocess
import sys

import evidence

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXEMPT = evidence.DECLARATIONS
HOST_TESTS = ["make", "-s", "-C", ROOT, "-f", "scripts/build/host_tests.mk", "COVERAGE=1"]
# What the gate says of a source no host test runs besides evidence.py's
# verdicts: no declaration of it; and of a declaration, that a host test runs
# its source, or that no module has it.
UNDECLARED = "undeclared"
HOST_TESTED = "host-tested"
NO_SOURCE = "no-source"
# The verdicts that fail the gate.
FAILING = (UNDECLARED, HOST_TESTED, NO_SOURCE)
PROFILES = os.path.join(ROOT, "build", "host-coverage", "profiles")
MERGED = os.path.join(ROOT, "build", "host-coverage", "coverage.profdata")
DEFAULT_MINIMUM = 90.0
OUR_FOLDERS = ("core/", "host/", "emulator/", "boards/", "interface/", "patches/")
OUR_FILE_ENDINGS = (".cpp", ".hpp", ".h")
# The harness every host test reports through, whose untested lines are
# those of a check that fails.
TEST_HARNESS = "core/testing/"


def tool(name):
    """The command that runs the LLVM tool NAME of the compiler's own
    toolchain."""
    if shutil.which("xcrun"):
        return ["xcrun", name]
    return [name]


def sources():
    """Our modules' sources, and those the host tests compile."""
    lines = subprocess.run(HOST_TESTS + ["print-sources"], check=True, capture_output=True, text=True).stdout
    modules, tested = set(), set()
    for line in lines.splitlines():
        kind, _, *files = line.split()
        (modules if kind == "module" else tested).update(files)
    return modules, tested


def run_tests():
    """Builds and runs the instrumented host tests, one job per core, each
    program writing its profile into PROFILES under its process's number;
    returns their programs. Raises subprocess.CalledProcessError where a
    build or a program fails, once the make's output, which names it, is
    printed."""
    jobs = "-j%d" % (os.cpu_count() or 2)
    subprocess.run(HOST_TESTS + ["all", jobs], check=True)
    programs = subprocess.run(HOST_TESTS + ["print-programs"], check=True, capture_output=True,
                              text=True).stdout.split()
    shutil.rmtree(PROFILES, ignore_errors=True)
    os.makedirs(PROFILES)
    environment = dict(os.environ, LLVM_PROFILE_FILE=os.path.join(PROFILES, "%p.profraw"))
    # The make prints a line a program, which the report leaves out unless
    # one fails.
    ran = subprocess.run(HOST_TESTS + ["run-programs", jobs], cwd=ROOT, env=environment, capture_output=True,
                         text=True)
    if ran.returncode != 0:
        print(ran.stdout + ran.stderr, end="")
        ran.check_returncode()
    profiles = [os.path.join(PROFILES, name) for name in os.listdir(PROFILES)]
    subprocess.run(tool("llvm-profdata") + ["merge", "-sparse", "-o", MERGED] + profiles, check=True)
    return programs


def line_coverage(programs):
    """Each file the programs ran, relative to the tree's root: (lines
    covered, lines)."""
    objects = [argument for program in programs[1:] for argument in ("-object", os.path.join(ROOT, program))]
    exported = subprocess.run(tool("llvm-cov") + ["export", "-summary-only", "-instr-profile", MERGED,
                                                  os.path.join(ROOT, programs[0])] + objects,
                              check=True, capture_output=True, text=True).stdout
    found = {}
    for file in json.loads(exported)["data"][0]["files"]:
        path = os.path.relpath(os.path.realpath(file["filename"]), ROOT)
        lines = file["summary"]["lines"]
        found[path] = (lines["covered"], lines["count"])
    return found


def ours(path):
    """True if PATH is a source or header of our modules, not a test."""
    return (path.startswith(OUR_FOLDERS) and path.endswith(OUR_FILE_ENDINGS) and not path.startswith(TEST_HARNESS)
            and not path.endswith("_test.cpp") and "/stubs/" not in path)


def external_verdicts(untested, modules, declarations, root=ROOT):
    """What the gate says of the module sources that no host test runs, and
    of the declarations.

    UNTESTED is the set of those sources, MODULES every module's source, and
    DECLARATIONS what evidence.read_declarations() gives. Returns a list of
    (verdict, path, declaration) sorted by path: evidence.verdict() for each
    declared source of UNTESTED, UNDECLARED for one without a declaration,
    and HOST_TESTED or NO_SOURCE for a declaration of a source a host test
    runs or of no module's source. The declaration is None where there is
    none for the path, and where its source is not one of UNTESTED."""
    artifacts = {test: evidence.read_artifact(test, root) for test in evidence.ARTIFACT_TESTS}
    blobs = evidence.working_blobs(sorted(untested & declarations.keys()), root)
    found = []
    for path in sorted(untested | declarations.keys()):
        declaration = declarations.get(path)
        if path not in untested:
            found.append((HOST_TESTED if path in modules else NO_SOURCE, path, None))
        elif declaration is None:
            found.append((UNDECLARED, path, None))
        else:
            found.append((evidence.verdict(declaration, artifacts, blobs.get(path)), path, declaration))
    return found


def external_line(verdict, path, declaration):
    """The report's line for PATH with VERDICT and DECLARATION, as
    external_verdicts() gives them."""
    listing = os.path.relpath(EXEMPT, ROOT)
    if verdict == UNDECLARED:
        return "FAIL no host test runs %s, and %s doesn't declare it" % (path, listing)
    if verdict == HOST_TESTED:
        return "FAIL %s declares %s, which a host test runs: take it out" % (listing, path)
    if verdict == NO_SOURCE:
        return "FAIL %s declares %s, which no module has" % (listing, path)
    return "%-10s %s (%s, %s)" % (verdict, path, declaration.test, declaration.scenario)


def main(arguments):
    """Runs the gate (see the module's docstring)."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--minimum", type=float, default=DEFAULT_MINIMUM)
    options = parser.parse_args(arguments)

    modules, tested = sources()
    covered = line_coverage(run_tests())
    failures = 0
    host_lines = collections.Counter()
    for path, (lines_covered, lines) in sorted(covered.items()):
        if not ours(path) or lines == 0:
            continue
        percent = 100.0 * lines_covered / lines
        verdict = "ok" if percent >= options.minimum else "FAIL"
        failures += verdict == "FAIL"
        host_lines.update(files=1, covered=lines_covered, lines=lines)
        print("%-4s %6.1f %%  %4d of %4d lines  %s" % (verdict, percent, lines_covered, lines, path))
    verdicts = collections.Counter()
    for verdict, path, declaration in external_verdicts(modules - tested, modules, evidence.read_declarations()):
        verdicts[verdict] += 1
        failures += verdict in FAILING
        print(external_line(verdict, path, declaration))
    unproven = sum(count for verdict, count in verdicts.items() if verdict not in FAILING + (evidence.EVIDENCED,))
    print("Host tests: %d of %d lines (%.1f %%) of %d files" % (host_lines["covered"], host_lines["lines"],
                                                                 100.0 * host_lines["covered"] / max(host_lines["lines"], 1),
                                                                 host_lines["files"]))
    print("Tested elsewhere with current evidence (%s): %d sources" % (evidence.EVIDENCE_FOLDER,
                                                                       verdicts[evidence.EVIDENCED]))
    print("Unproven, declared in %s without current evidence: %d sources" % (os.path.relpath(EXEMPT, ROOT), unproven))
    if failures:
        print("Coverage: %d file(s) below %.0f %% of their lines or not accounted for." % (failures, options.minimum))
        return 1
    elsewhere = ("%d source(s) no host test runs are unproven" % unproven if unproven
                 else "every source no host test runs has current evidence")
    print("Coverage: every file the host tests run has %.0f %% of its lines or more; %s." % (options.minimum, elsewhere))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

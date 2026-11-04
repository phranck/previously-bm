#!/usr/bin/env python3
"""The coverage gate: how much of our code the host tests run.

    scripts/gates/coverage.py [--minimum PERCENT]

builds the host tests instrumented for clang's source-based coverage
(scripts/build/host_tests.mk with COVERAGE=1, into build/host-coverage/),
runs them, and reports the lines each of our modules' sources and headers
ran. A file of ours that a host test runs fails below the minimum, 90 % of
its lines. A module's source that no host test runs fails too, unless
coverage_exempt.txt beside this script names it and where it is tested
instead: on the Pi, or in the desktop simulator.

The coverage tools have to match the compiler that built the tests: Xcode's
through xcrun on macOS, llvm-profdata and llvm-cov on the PATH elsewhere.

Only Python's standard library is needed (docs/adr/0008).
"""

import argparse
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXEMPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "coverage_exempt.txt")
HOST_TESTS = ["make", "-s", "-C", ROOT, "-f", "scripts/build/host_tests.mk", "COVERAGE=1"]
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


def exempt_paths(path=EXEMPT):
    """The paths the exemption list names: the first word of each line
    that is not blank or a comment."""
    paths = []
    with open(path, encoding="utf-8") as listing:
        for line in listing:
            words = line.split("#", 1)[0].split()
            if words:
                paths.append(words[0])
    return paths


def exempt(source, paths):
    """True if SOURCE is one of PATHS, or in a folder of PATHS that ends
    in /."""
    return any(source == path or (path.endswith("/") and source.startswith(path)) for path in paths)


def sources():
    """Our modules' sources, and those the host tests compile."""
    lines = subprocess.run(HOST_TESTS + ["print-sources"], check=True, capture_output=True, text=True).stdout
    modules, tested = set(), set()
    for line in lines.splitlines():
        kind, _, *files = line.split()
        (modules if kind == "module" else tested).update(files)
    return modules, tested


def run_tests():
    """Builds and runs the instrumented host tests; returns their programs."""
    subprocess.run(HOST_TESTS + ["all", "-j%d" % (os.cpu_count() or 2)], check=True)
    programs = subprocess.run(HOST_TESTS + ["print-programs"], check=True, capture_output=True,
                              text=True).stdout.split()
    shutil.rmtree(PROFILES, ignore_errors=True)
    os.makedirs(PROFILES)
    for program in programs:
        environment = dict(os.environ, LLVM_PROFILE_FILE=os.path.join(PROFILES, "%p.profraw"))
        subprocess.run([os.path.join(ROOT, program)], cwd=ROOT, env=environment, check=True,
                       stdout=subprocess.DEVNULL)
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


def main(arguments):
    """Runs the gate (see the module's docstring)."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--minimum", type=float, default=DEFAULT_MINIMUM)
    options = parser.parse_args(arguments)

    modules, tested = sources()
    covered = line_coverage(run_tests())
    paths = exempt_paths()
    failures = 0
    for path, (lines_covered, lines) in sorted(covered.items()):
        if not ours(path) or lines == 0:
            continue
        percent = 100.0 * lines_covered / lines
        verdict = "ok" if percent >= options.minimum else "FAIL"
        failures += verdict == "FAIL"
        print("%-4s %6.1f %%  %4d of %4d lines  %s" % (verdict, percent, lines_covered, lines, path))
    for source in sorted(modules - tested):
        if not exempt(source, paths):
            print("FAIL no host test runs %s, and %s doesn't name it" % (source, os.path.relpath(EXEMPT, ROOT)))
            failures += 1
    print("Not run by the host tests, tested elsewhere (%s): %d sources" %
          (os.path.relpath(EXEMPT, ROOT), len(modules - tested)))
    if failures:
        print("Coverage: %d file(s) below %.0f %% of their lines or not accounted for." % (failures, options.minimum))
        return 1
    print("Coverage: every file the host tests run has %.0f %% of its lines or more." % options.minimum)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

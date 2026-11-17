#!/usr/bin/env python3
"""Runs a host test of Circle's changes against the Circle commit before the change.

`docs/adr/0009` asks of every change to Circle that its host test fails
without it. This builds one test of `tests/circle/` from a Circle commit of
the caller's choosing, the parent of the change, into a folder of its own
under `build/red/`, runs it, and says whether it ended with a failure there.
A test that passes, hangs or does not build is no evidence, so each of them
ends this program with a failure.

    python3 tests/circle/red_run.py tests/circle/tcp_half_open_test 1b5e1252 \\
        --sources /path/to/circle \\
        [--make-variable CIRCLE_EXTRA_WARNINGS=-Wno-deprecated-volatile ...]

This file is part of Previously. See LICENSE for licensing details.
"""

from __future__ import annotations

import argparse
import enum
import subprocess
import sys
from pathlib import Path

#: The Circle repository the tests build from by default, the pinned
#: integration's (`CIRCLE_SOURCES` in `tests/circle/module.mk`).
DEFAULT_SOURCES = "third_party/circle-stdlib/libs/circle"
#: The make file that builds the host tests, from the tree's root.
HOST_TESTS_MAKEFILE = "scripts/build/host_tests.mk"
#: Where each revision's build goes, one folder per revision below it.
RED_ROOT = Path("build/red")
#: How many hex digits of the revision name its build folder.
REVISION_DIGITS = 12
#: Seconds a test may run before it counts as hanging; the Circle tests
#: finish in well under one.
TIMEOUT_SECONDS = 60


class Verdict(enum.Enum):
    """What one run of a test against the commit before its change shows."""

    #: It ended with a failure: the evidence `docs/adr/0009` asks for.
    RED = "red"
    #: It passed, so it does not detect what the change fixes.
    GREEN = "green"
    #: It ran past `TIMEOUT_SECONDS`; a hang is not a failure.
    HANG = "hang"
    #: It did not build, so it never ran.
    NOT_BUILT = "not built"


def verdict(built: bool, timed_out: bool, returncode: int | None) -> Verdict:
    """Says what a run shows.

    @param built Whether the test built.
    @param timed_out Whether it ran past `TIMEOUT_SECONDS`.
    @param returncode Its exit status: `0` for a pass, any other number for
        a failure, a negative one for a signal such as the `SIGABRT` of a
        failed `assert()`; `None` when it did not end.
    @returns `Verdict.RED` only for a test that built and ended with a
        failure.
    """
    if not built:
        return Verdict.NOT_BUILT
    if timed_out or returncode is None:
        return Verdict.HANG
    return Verdict.GREEN if returncode == 0 else Verdict.RED


def resolve(sources: str, revision: str) -> str:
    """Names a revision by its full commit hash.

    @param sources The Circle repository.
    @param revision Anything `git rev-parse` takes.
    @returns The commit's full hash.
    @throws subprocess.CalledProcessError when the repository has no such
        commit.
    """
    return subprocess.run(["git", "-C", sources, "rev-parse", "--verify", f"{revision}^{{commit}}"],
                          check=True, capture_output=True, text=True).stdout.strip()


def build(test: str, sources: str, commit: str, variables: list[str]) -> Path | None:
    """Builds a test from a Circle commit into that commit's folder.

    @param test The test as `tests/circle/module.mk` names it, such as
        `tests/circle/tcp_half_open_test`.
    @param sources The Circle repository.
    @param commit The commit's full hash.
    @param variables Further variables for make, each `NAME=VALUE`, such as
        a warning flag the commit's own code needs; none by default.
    @returns The program, or `None` when the build failed; make's output
        goes to this program's.
    """
    out = RED_ROOT / commit[:REVISION_DIGITS]
    program = out / test
    result = subprocess.run(["make", "-f", HOST_TESTS_MAKEFILE, f"OUT={out}", f"CIRCLE_SOURCES={sources}",
                             f"CIRCLE_REVISION={commit}", *variables, str(program)], check=False)
    return program if result.returncode == 0 else None


def run(program: Path) -> tuple[bool, int | None]:
    """Runs a test program, its output going to this program's.

    @param program The program.
    @returns Whether it ran past `TIMEOUT_SECONDS`, and its exit status, or
        `None` when it was stopped for that.
    """
    try:
        return False, subprocess.run([str(program)], check=False, timeout=TIMEOUT_SECONDS).returncode
    except subprocess.TimeoutExpired:
        return True, None


def main(arguments: list[str]) -> int:
    """Builds and runs one test against one Circle commit and reports the verdict.

    @param arguments The command line without the program's name.
    @returns `0` when the test ended with a failure, `1` otherwise.
    """
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("test", help="the test, as tests/circle/module.mk names it")
    parser.add_argument("revision", help="the Circle commit before the change the test checks")
    parser.add_argument("--sources", default=DEFAULT_SOURCES, help="the Circle repository the commit is in")
    parser.add_argument("--make-variable", action="append", default=[], metavar="NAME=VALUE",
                        help="a further variable for make, such as a warning flag the commit's own code needs")
    options = parser.parse_args(arguments)
    commit = resolve(options.sources, options.revision)
    program = build(options.test, options.sources, commit, options.make_variable)
    timed_out, returncode = run(program) if program is not None else (False, None)
    result = verdict(program is not None, timed_out, returncode)
    print(f"{options.test} at {commit[:REVISION_DIGITS]}: {result.value} (exit status {returncode})")
    return 0 if result is Verdict.RED else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

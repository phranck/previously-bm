#!/usr/bin/env python3
"""Initialize the submodules a build uses, each at the revision its parent pins.

    python3 scripts/build/submodules.py REPOSITORY PATH...

Each PATH is a submodule of the repository in the folder REPOSITORY or of a
submodule inside it, given from REPOSITORY down, such as
libs/circle/addon/wlan/hostap in third_party/circle-stdlib, where hostap is
a submodule of libs/circle. A PATH's own submodules and the other submodules
of its parent stay as they are, so a submodule no build uses is never cloned.
The Makefile's `make submodules` calls it for circle-stdlib with
prvsly_stdlib_submodules (scripts/build/libraries.mk), the one list of what
circle-stdlib's configure and build read.

A submodule that is already checked out is put on its pinned revision again,
as `git submodule update` does.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import subprocess
import sys

# The mode the index gives a submodule's entry (a gitlink).
GITLINK_MODE = "160000"
# The line printed for each submodule initialized, in the build's own words:
# "  SUBMODULE <path>".
SUBMODULE_LINE = "  SUBMODULE %s"
# The exit status of a run that stopped on a PATH that names no submodule,
# on a git command that failed, or on a command line without its arguments.
EXIT_FAILED = 1
# The arguments a run needs: the repository and one path or more.
ARGUMENTS_MIN = 2


class SubmoduleError(Exception):
    """A PATH that is no submodule of the repository, with a message for
    people."""


def is_submodule(repository, path):
    """Whether PATH, relative to the repository in the folder REPOSITORY, is
    a submodule its index records."""
    listing = subprocess.run(["git", "-C", repository, "ls-files", "--stage", "--", path],
                             check=True, capture_output=True, text=True).stdout
    for entry in listing.splitlines():
        description, entry_path = entry.split("\t", 1)
        if entry_path == path and description.split(" ", 1)[0] == GITLINK_MODE:
            return True
    return False


def initialize(repository, path, done):
    """Initializes the submodule PATH, relative to the repository in the
    folder REPOSITORY, and every submodule on the way down to it, each at the
    revision its parent pins. DONE is the set of (repository, path) pairs
    already initialized, which it adds to. Raises SubmoduleError where PATH
    names no submodule."""
    parts = path.split("/")
    for length in range(1, len(parts) + 1):
        prefix = "/".join(parts[:length])
        if not is_submodule(repository, prefix):
            continue
        if (repository, prefix) not in done:
            print(SUBMODULE_LINE % os.path.join(repository, prefix), flush=True)
            subprocess.run(["git", "-C", repository, "submodule", "--quiet", "update", "--init", "--", prefix],
                           check=True)
            done.add((repository, prefix))
        if length < len(parts):
            initialize(os.path.join(repository, prefix), "/".join(parts[length:]), done)
        return
    raise SubmoduleError("%s is no submodule of %s" % (path, repository))


def main(arguments):
    """Initializes the submodules the command line names (see the module's
    description) and returns the exit status."""
    if len(arguments) < ARGUMENTS_MIN:
        print(__doc__, file=sys.stderr)
        return EXIT_FAILED
    repository, paths = arguments[0], arguments[1:]
    done = set()
    try:
        for path in paths:
            initialize(repository, path, done)
    except (SubmoduleError, subprocess.CalledProcessError) as error:
        print("submodules.py: %s" % error, file=sys.stderr)
        return EXIT_FAILED
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

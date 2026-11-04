#!/usr/bin/env python3
"""Circle's options for a board, as Doxygen is to read them.

    scripts/gates/circle_options.py pi4|pi5

prints one `PREDEFINED += NAME[=VALUE]` line per define that circle-stdlib's
configure wrote into the board's Circle Config.mk (scripts/build/libraries.mk,
scripts/build/circle_options.mk), so the documentation gate (docs.sh) and the
pages (scripts/build/docs.py) read the code as the build compiles it. The
board's libraries have to be built.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# What configure writes its defines after, in Circle's Config.mk.
DEFINE_PREFIX = "DEFINE +="
DEFINE_FLAG = "-D"


def config_path(board, root=ROOT):
    """The Config.mk configure wrote for BOARD in the tree at ROOT."""
    return os.path.join(root, "build", board, "circle-stdlib", "libs", "circle", "Config.mk")


def defines(board, root=ROOT):
    """Each define of BOARD's Circle Config.mk in the tree at ROOT, as NAME or
    NAME=VALUE.

    Raises FileNotFoundError, naming the build that writes it, where the
    board's libraries are not built."""
    path = config_path(board, root)
    if not os.path.isfile(path):
        raise FileNotFoundError("%s is not there: build the %s's libraries first (make %s)" % (
            os.path.relpath(path, root), board, board))
    found = []
    with open(path, encoding="utf-8") as config:
        for line in config:
            if line.startswith(DEFINE_PREFIX):
                found += [word[len(DEFINE_FLAG):] for word in line[len(DEFINE_PREFIX):].split()
                          if word.startswith(DEFINE_FLAG)]
    return found


def predefined(board, root=ROOT):
    """BOARD's defines, in the tree at ROOT, as the lines a Doxyfile takes
    them in."""
    return "".join("PREDEFINED += %s\n" % define for define in defines(board, root))


def main(arguments):
    """Prints the board's lines (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    try:
        sys.stdout.write(predefined(arguments[0]))
    except FileNotFoundError as missing:
        print(missing, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

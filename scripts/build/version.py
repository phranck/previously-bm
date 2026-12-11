#!/usr/bin/env python3
"""Previously BM's version: the product's name, its release number, the
Control Board's release number and the commit a build is made from.

    python3 scripts/build/version.py [--release | --control-board | --product | --commit]

Without an option it prints the release and the commit, as "0.2.0 (1a2b3c4)".
--release prints the release alone, --control-board the Control Board's, --product the
product's name, and --commit the commit alone, with "-dirty" when the tree's
own tracked files have uncommitted changes. Untracked files and the
submodules don't count here. A release also wants every untracked file it
is built from committed and every submodule at its pinned revision, which
check_card.py --release checks (release_inputs.py). The kernels, the card's
check and the test loop all take the version from here, and the Control
Board and the admin's GET /api/pi the product's name and the Control Board's
release.
"""

import os
import subprocess
import sys

#: What a person reads this product as, on the Control Board's Info panel and
#: in the admin's About panel.
PRODUCT = "Previously BM"
#: The product's release, as x.y.z.
RELEASE = "0.2.1"
#: The Control Board's own release, as x.y.z, raised where the code of the
#: menu F12 opens changed since the release before.
CONTROL_BOARD_RELEASE = "1.0.0"

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# What commit() gives outside a git checkout.
UNKNOWN_COMMIT = "unknown"
DIRTY_SUFFIX = "-dirty"


def commit(root=ROOT):
    """The short hash of the commit checked out at ROOT, with DIRTY_SUFFIX
    if its tracked files differ from it, or UNKNOWN_COMMIT outside git."""
    head = subprocess.run(["git", "-C", root, "rev-parse", "--short", "HEAD"],
                          capture_output=True, text=True, check=False)
    if head.returncode != 0:
        return UNKNOWN_COMMIT
    changed = subprocess.run(["git", "-C", root, "diff", "--quiet", "--ignore-submodules", "HEAD"],
                             capture_output=True, check=False)
    return head.stdout.strip() + (DIRTY_SUFFIX if changed.returncode != 0 else "")


def main(arguments):
    """Prints what ARGUMENTS ask for (see the module's docstring)."""
    if arguments == ["--release"]:
        print(RELEASE)
    elif arguments == ["--control-board"]:
        print(CONTROL_BOARD_RELEASE)
    elif arguments == ["--product"]:
        print(PRODUCT)
    elif arguments == ["--commit"]:
        print(commit())
    elif not arguments:
        print("%s (%s)" % (RELEASE, commit()))
    else:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

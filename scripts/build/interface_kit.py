#!/usr/bin/env python3
"""The files of the admin's kit the menu is drawn from, read out of this tree.

The kit is the interface and web folders of the submodule previously-admin at the root of this
repository, pinned to a tag. kit_file() gives the path of one of its files, and kit_files()
lists every file below a folder, so the generators read what the tree holds
and nothing else. A change to the kit is a change to these files, and the
headers and the admin's table are made again at the next build.

Only Python's standard library is needed (docs/adr/0008).
"""

import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


class KitError(Exception):
    """A kit file that is not in the tree, with a message for people."""


def kit_file(name):
    """The path of the kit's file NAME, a path from the root of the tree.
    Raises KitError where the tree holds no such file."""
    path = os.path.join(ROOT, name)
    if not os.path.isfile(path):
        raise KitError("%s is not in the tree" % name)
    return path


def kit_files(folder):
    """Every file below FOLDER, a path from the root of the tree, sorted."""
    found = []
    for directory, _, names in os.walk(os.path.join(ROOT, folder)):
        for name in names:
            found.append(os.path.relpath(os.path.join(directory, name), ROOT))
    return sorted(found)

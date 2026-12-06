#!/usr/bin/env python3
"""Puts MAME's i860 decoder at its pinned commit into third_party/mame-i860.

    python3 scripts/build/fetch_mame_i860.py [COMMIT]

The NeXTdimension's core builds MAME's src/devices/cpu/i860/i860dec.hxx in
(emulator/dimension/i860.cpp). The tree keeps that one file as MAME has it,
and the build applies patches/mame-i860/ to a copy of it
(scripts/build/mame_i860.mk). mame_i860.json pins the commit, the file's
path in MAME's repository and its SHA-256.

Without COMMIT it restores the pinned file: a file already there with the
pinned digest stays, any other is fetched again and kept only with that
digest. With COMMIT it fetches the file at that commit and pins it with
its digest, so the result is committed together with mame_i860.json and
the patches that still apply to it. Needs only Python's standard library
(docs/adr/0008).
"""

import json
import os
import sys
import tempfile

import pinned

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PIN = os.path.join(ROOT, "scripts", "build", "mame_i860.json")
DESTINATION = os.path.join(ROOT, "third_party", "mame-i860")
# The decoder's name in DESTINATION and in what a fetch prints.
FILE_NAME = "i860dec.hxx"
# The files DESTINATION holds: the decoder, its license and what says where it comes from.
FILES = ("LICENSE-BSD-3-Clause.txt", "README.md", FILE_NAME)


def read_pin(path=PIN):
    """The pin at PATH: where MAME's raw files are, the commit, the file's path and its SHA-256."""
    with open(path, encoding="utf-8") as pin:
        return json.load(pin)


def write_pin(pin, path=PIN):
    """Writes PIN to PATH in the layout mame_i860.json has."""
    with open(path, "w", encoding="utf-8") as output:
        json.dump(pin, output, indent=2)
        output.write("\n")


def url_of(pin, commit=None):
    """The address of the file PIN names at COMMIT, or at the pinned commit if None."""
    return "%s/%s/%s" % (pin["raw"], pin["commit"] if commit is None else commit, pin["path"])


def fetch(commit=None, pin_path=PIN, destination=DESTINATION):
    """The decoder at COMMIT, or at the pinned one if None, in DESTINATION, pinned. Returns its path.

    Raises pinned.PinError if it can't be fetched or, at the pinned commit,
    isn't the pinned file, which leaves DESTINATION and the pin as they were.
    """
    pin = read_pin(pin_path)
    target = os.path.join(destination, FILE_NAME)
    name = "mame-i860/" + FILE_NAME
    if commit is None:
        return pinned.fetch(url_of(pin), pin["sha256"], target, name)
    with tempfile.TemporaryDirectory() as folder:
        fetched = os.path.join(folder, FILE_NAME)
        pinned.fetch_unpinned(url_of(pin, commit), fetched, name)
        sha256 = pinned.sha256_of(fetched)
        os.replace(fetched, target)
    pin["commit"] = commit
    pin["sha256"] = sha256
    write_pin(pin, pin_path)
    return target


def main(arguments):
    """Runs what ARGUMENTS ask for (see the module's docstring)."""
    if len(arguments) > 1 or (arguments and arguments[0].startswith("-")):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        path = fetch(arguments[0] if arguments else None)
    except pinned.PinError as error:
        print("fetch_mame_i860: %s" % error, file=sys.stderr)
        return 1
    print("MAME %s in %s" % (read_pin()["commit"], os.path.relpath(path, ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

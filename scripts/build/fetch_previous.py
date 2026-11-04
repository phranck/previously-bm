#!/usr/bin/env python3
"""Puts Previous's source at its pinned revision into third_party/previous.

    python3 scripts/build/fetch_previous.py [REVISION]
    python3 scripts/build/fetch_previous.py --pinned

Previous (https://previous.alternative-system.com/) is kept in Subversion
on SourceForge, so the tree holds an export of its trunk instead of a
submodule. previous.json pins the revision and lists what the export
leaves out:

    src/*.BIN, src/*.ASM   the NeXT's ROMs and a disassembly of one; the
                           ROMs are the user's own (docs/ROMS.txt)
    src/dimension/i860*    the NeXTdimension's i860 core, which Previously
                           does not ship
    disks                  Previous's blank disk images; the menu makes
                           blank disks itself

Without REVISION it exports the pinned revision. With REVISION, a number
or HEAD for the newest, it exports that one and pins it, as the revision
that last changed the trunk. Either way the export replaces
third_party/previous whole, so the result is committed together with
previous.json. --pinned prints the pinned revision, which the kernels
show beside their own version. Needs svn.
"""

import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PIN = os.path.join(ROOT, "scripts", "build", "previous.json")
DESTINATION = os.path.join(ROOT, "third_party", "previous")
# The export's folder inside the temporary one.
EXPORT_NAME = "previous"


class PreviousError(Exception):
    """A revision that couldn't be exported, with a message for people."""


def read_pin(path=PIN):
    """The pin at PATH: Previous's repository, its revision and what is left out."""
    with open(path, encoding="utf-8") as pin:
        return json.load(pin)


def write_pin(pin, path=PIN):
    """Writes PIN to PATH in the layout previous.json has."""
    with open(path, "w", encoding="utf-8") as output:
        json.dump(pin, output, indent=2)
        output.write("\n")


def svn(*arguments):
    """Runs svn with ARGUMENTS and returns its output. Raises PreviousError
    if svn is missing or fails."""
    try:
        done = subprocess.run(["svn"] + list(arguments), capture_output=True, text=True, check=False)
    except FileNotFoundError as error:
        raise PreviousError("svn is not installed (brew install subversion)") from error
    if done.returncode != 0:
        raise PreviousError("svn %s: %s" % (arguments[0], done.stderr.strip()))
    return done.stdout


def last_changed(url, revision):
    """The revision that last changed URL as of REVISION (a number or HEAD)."""
    return int(svn("info", "--show-item", "last-changed-revision", "-r", str(revision), url))


def leave_out(folder, patterns):
    """Deletes what PATTERNS match in FOLDER, files and folders alike, and
    returns their paths from FOLDER, sorted."""
    left_out = []
    for pattern in patterns:
        for path in glob.glob(os.path.join(folder, pattern)):
            if os.path.isdir(path) and not os.path.islink(path):
                shutil.rmtree(path)
            else:
                os.remove(path)
            left_out.append(os.path.relpath(path, folder))
    return sorted(left_out)


def replace(source, destination):
    """Puts the folder SOURCE in place of the folder DESTINATION."""
    if os.path.isdir(destination):
        shutil.rmtree(destination)
    shutil.move(source, destination)


def fetch(revision=None, pin_path=PIN, destination=DESTINATION):
    """Exports Previous at REVISION, or at the pinned one if None, into
    DESTINATION without what the pin leaves out, and pins it. Returns the
    revision. Raises PreviousError if the export fails, which leaves
    DESTINATION as it was."""
    pin = read_pin(pin_path)
    number = last_changed(pin["url"], pin["revision"] if revision is None else revision)
    with tempfile.TemporaryDirectory() as folder:
        export = os.path.join(folder, EXPORT_NAME)
        svn("export", "--quiet", "-r", str(number), pin["url"], export)
        leave_out(export, pin["left_out"])
        replace(export, destination)
    pin["revision"] = number
    write_pin(pin, pin_path)
    return number


def main(arguments):
    """Runs what ARGUMENTS ask for (see the module's docstring)."""
    if arguments == ["--pinned"]:
        print(read_pin()["revision"])
        return 0
    if len(arguments) > 1 or (arguments and arguments[0].startswith("-")):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        number = fetch(arguments[0] if arguments else None)
    except PreviousError as error:
        print("fetch_previous: %s" % error, file=sys.stderr)
        return 1
    print("Previous r%d in %s" % (number, os.path.relpath(DESTINATION, ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

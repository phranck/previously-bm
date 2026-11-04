#!/usr/bin/env python3
"""Puts the Pi's boot files and the Wi-Fi firmware on a card.

    python3 scripts/build/fetch_firmware.py CARD_FOLDER

Every file firmware.json lists comes from its source, at the commit pinned
there, into the cache once ($PRVSLY_CACHE, else ~/.cache/previously), and
is used only if its SHA-256 is the one listed (pinned.py). An entry with
a section puts that licence text of its file on the card, as a Debian
copyright file lays it out; any other entry puts the file as it is. "make
card" runs this.
"""

import json
import os
import shutil
import sys

import pinned

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MANIFEST = os.path.join(ROOT, "scripts", "build", "firmware.json")
# A Debian copyright file's licence paragraph starts with this field.
LICENSE_FIELD = "License:"


class FirmwareError(Exception):
    """A file that couldn't be fetched or isn't the one listed, with a
    message for people."""


def default_cache():
    """The cache's folder: $PRVSLY_CACHE, as scripts/build/toolchain.mk
    takes it, else previously under $XDG_CACHE_HOME or ~/.cache."""
    if os.environ.get("PRVSLY_CACHE"):
        return os.environ["PRVSLY_CACHE"]
    return os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "previously")


def read_manifest(path=MANIFEST):
    """The list at PATH: its sources and its files."""
    with open(path, encoding="utf-8") as manifest:
        return json.load(manifest)


def cached(manifest, entry, cache):
    """The cached file for ENTRY of MANIFEST in CACHE, fetched first if the
    cache lacks it or holds it without its digest. Raises FirmwareError if
    it can't be fetched or the fetched file has another digest, which then
    stays out of the cache."""
    source = manifest["sources"][entry["source"]]
    target = os.path.join(cache, "firmware", entry["source"], source["commit"], entry["path"])
    url = source["url"].format(commit=source["commit"]) + entry["path"]
    try:
        return pinned.fetch(url, entry["sha256"], target, entry["path"])
    except pinned.PinError as error:
        raise FirmwareError(str(error)) from error


def section(text, name):
    """The licence paragraph NAME of a Debian copyright file's TEXT: from
    its "License: NAME" line up to the next "License:" line, the last such
    paragraph if there are several. Raises FirmwareError if there is none."""
    heading = "%s %s" % (LICENSE_FIELD, name)
    found = None
    taking = False
    for line in text.splitlines(keepends=True):
        if line.rstrip("\n") == heading:
            found = [line]
            taking = True
            continue
        if line.startswith(LICENSE_FIELD):
            taking = False
        if taking:
            found.append(line)
    if found is None:
        raise FirmwareError("no licence %s in the copyright file" % name)
    return "".join(found)


def put(manifest, card, cache):
    """Puts every file of MANIFEST on the card in the folder CARD, through
    CACHE. Raises FirmwareError on the first file that can't be put."""
    for entry in manifest["files"]:
        source = cached(manifest, entry, cache)
        destination = os.path.join(card, entry["card"])
        os.makedirs(os.path.dirname(destination), exist_ok=True)
        if "section" in entry:
            with open(source, encoding="utf-8") as copyright_file:
                text = section(copyright_file.read(), entry["section"])
            with open(destination, "w", encoding="utf-8") as licence:
                licence.write(text)
        else:
            shutil.copyfile(source, destination)


def main(arguments):
    """Puts the firmware on the card ARGUMENTS name."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        put(read_manifest(), arguments[0], default_cache())
    except FirmwareError as error:
        print("fetch_firmware: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

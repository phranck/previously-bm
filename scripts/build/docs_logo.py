#!/usr/bin/env python3
"""Writes the logo the documentation's pages show in their top left corner:
the Pi 5 racing in from the left, out of the hero at previous.li.

    python3 scripts/build/docs_logo.py

The hero is drawn by site/hero.py in phranck/previous.li, and that is the one
source of this board and its trail. This fetches site/hero.svg as it is in the
commit HERO_COMMIT, keeps it only with the SHA-256 HERO_SHA256 (pinned.py),
keeps the board's trail and the board, which are the first picture and the
first drawing in it, and writes them as scripts/build/docs-logo.svg, cut to
their own box. scripts/build/docs.py hands that file to Doxygen. To follow a
new hero, set HERO_COMMIT to the website's commit and HERO_SHA256 to its
hero's digest, which `curl -sL URL | shasum -a 256` gives, run this again, and
commit what it writes.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import sys
import xml.etree.ElementTree as ElementTree

import pinned

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DESTINATION = os.path.join(ROOT, "scripts", "build", "docs-logo.svg")
# Where a fetched hero is kept, named by its commit, so it is fetched once.
CACHE = os.path.join(ROOT, "build", "docs-logo")
# The website's commit the logo is cut from: the last that changed its hero.
HERO_COMMIT = "978bf2460bc568157fbf107275b12ad3e7293883"
# The SHA-256 of site/hero.svg in HERO_COMMIT; a hero with any other is refused.
HERO_SHA256 = "ffebbd41a57dbef12c0a0fc458d5c4c770c432296b9d7ccf1c4ac9057ff9b1b6"
# Where the website keeps its hero in a commit.
HERO_URL = "https://git.layered.work/phranck/previous.li/raw/commit/{commit}/site/hero.svg"

SVG = "http://www.w3.org/2000/svg"
XLINK = "http://www.w3.org/1999/xlink"
# The hero lays down each trail as a picture and the board as a drawing of its
# own, the board's trail and the board before the cube's.
TRAIL_TAG = "{%s}image" % SVG
BOARD_TAG = "{%s}svg" % SVG
BOX = ("x", "y", "width", "height")
KILOBYTE = 1024


class LogoError(Exception):
    """A hero the logo can't be cut out of, with a message for people."""


def box_of(element):
    """ELEMENT's x, y, width and height in the hero, as numbers."""
    try:
        return tuple(float(element.get(name, "0")) for name in BOX)
    except ValueError as error:
        raise LogoError("the hero's %s has a box that is not a number" % element.tag) from error


def racing_board(hero):
    """The board and its trail out of HERO, the text of the website's
    hero.svg, as the text of an SVG cut to their box.

    Raises LogoError where HERO holds no trail or no board."""
    ElementTree.register_namespace("", SVG)
    ElementTree.register_namespace("xlink", XLINK)
    try:
        root = ElementTree.fromstring(hero)
    except ElementTree.ParseError as error:
        raise LogoError("the hero is not SVG: %s" % error) from error
    trail = root.find(TRAIL_TAG)
    board = root.find(BOARD_TAG)
    if trail is None or board is None:
        raise LogoError("the hero holds no picture of a trail or no drawing of a board")
    boxes = [box_of(trail), box_of(board)]
    left = min(x for x, _, _, _ in boxes)
    top = min(y for _, y, _, _ in boxes)
    right = max(x + width for x, _, width, _ in boxes)
    bottom = max(y + height for _, y, _, height in boxes)
    for element in (trail, board):
        element.set("x", "%g" % (float(element.get("x")) - left))
        element.set("y", "%g" % (float(element.get("y")) - top))
    logo = ElementTree.Element("{%s}svg" % SVG, {
        "width": "%g" % (right - left), "height": "%g" % (bottom - top),
        "viewBox": "0 0 %g %g" % (right - left, bottom - top)})
    logo.extend([trail, board])
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            "<!-- Written by scripts/build/docs_logo.py out of previous.li's site/hero.svg. -->\n"
            + ElementTree.tostring(logo, encoding="unicode") + "\n")


def hero(commit=HERO_COMMIT, sha256=HERO_SHA256, cache=CACHE, url=HERO_URL):
    """The text of the website's hero in COMMIT, fetched from URL into CACHE
    first where it is not there, and kept only with the SHA-256 SHA256.
    Raises LogoError where it can't be had or has another digest."""
    name = "hero-%s.svg" % commit
    try:
        path = pinned.fetch(url.format(commit=commit), sha256, os.path.join(cache, name), name)
    except pinned.PinError as error:
        raise LogoError(str(error)) from error
    with open(path, encoding="utf-8") as text:
        return text.read()


def main(arguments):
    """Writes the logo (see the module's docstring)."""
    if arguments:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        logo = racing_board(hero())
    except LogoError as error:
        print("docs_logo: %s" % error, file=sys.stderr)
        return 1
    with open(DESTINATION, "w", encoding="utf-8") as output:
        output.write(logo)
    print("The racing board in %s, %d KB" % (os.path.relpath(DESTINATION, ROOT), len(logo) // KILOBYTE))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

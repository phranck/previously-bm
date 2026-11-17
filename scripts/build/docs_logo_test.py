#!/usr/bin/env python3
"""Tests of docs_logo.py: the logo holds the board's trail and the board and
nothing else of the hero, cut to their box, a hero without them is refused,
and so is a hero that is not the one pinned.

    python3 scripts/build/docs_logo_test.py
"""

import contextlib
import hashlib
import io
import os
import pathlib
import tempfile
import unittest
import xml.etree.ElementTree as ElementTree

import docs_logo

# A hero laid out as site/hero.py lays it out: the board's trail, the cube's
# trail, the board as a drawing of its own, the cube, the button.
HERO = """<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
     width="1501.79" height="383" viewBox="0 0 1501.79 383">
  <defs><filter id="thrown"/></defs>
  <image x="0" y="30" width="720" height="240" opacity="0.85" xlink:href="data:image/png;base64,TRAIL"/>
  <image x="1011.25" y="0" width="490.541" height="300" xlink:href="data:image/png;base64,CUBETRAIL"/>
  <svg x="360" y="30" width="360" height="240" viewBox="0 0 72 48" shape-rendering="crispEdges">
    <rect x="1" y="1" width="66" height="43" fill="#aaa"/>
  </svg>
  <image x="1011.25" y="0" width="245.27" height="300" xlink:href="data:image/png;base64,CUBE"/>
  <g filter="url(#thrown)"><path d="M0 0"/></g>
</svg>
"""
SVG = "{http://www.w3.org/2000/svg}"
HREF = "{http://www.w3.org/1999/xlink}href"


class RacingBoardTest(unittest.TestCase):
    def setUp(self):
        self.logo = ElementTree.fromstring(docs_logo.racing_board(HERO))

    def test_the_logo_is_cut_to_the_trail_and_the_board(self):
        self.assertEqual((self.logo.get("width"), self.logo.get("height"), self.logo.get("viewBox")),
                         ("720", "240", "0 0 720 240"))

    def test_the_trail_and_the_board_keep_their_places_within_it(self):
        trail, board = list(self.logo)
        self.assertEqual((trail.tag, trail.get("x"), trail.get("y"), trail.get(HREF)),
                         (SVG + "image", "0", "0", "data:image/png;base64,TRAIL"))
        self.assertEqual((board.tag, board.get("x"), board.get("y"), board.get("viewBox")),
                         (SVG + "svg", "360", "0", "0 0 72 48"))
        self.assertEqual(len(board), 1)

    def test_nothing_else_of_the_hero_comes_along(self):
        self.assertEqual([element.tag for element in self.logo.iter()],
                         [SVG + "svg", SVG + "image", SVG + "svg", SVG + "rect"])


class RefusedTest(unittest.TestCase):
    def test_a_hero_without_a_board_is_refused(self):
        with self.assertRaises(docs_logo.LogoError):
            docs_logo.racing_board('<svg xmlns="http://www.w3.org/2000/svg"><image x="0" y="0"/></svg>')

    def test_text_that_is_not_svg_is_refused(self):
        with self.assertRaises(docs_logo.LogoError):
            docs_logo.racing_board("<html><body>Not Found")


# The commit the test's hero stands in for.
COMMIT = "c0ffee"


class PinnedHeroTest(unittest.TestCase):
    """The hero is taken from its commit, and only with its pinned digest."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        source = pathlib.Path(self.folder.name, COMMIT, "hero.svg")
        source.parent.mkdir()
        source.write_text(HERO, encoding="utf-8")
        self.url = pathlib.Path(self.folder.name).as_uri() + "/{commit}/hero.svg"
        self.cache = os.path.join(self.folder.name, "cache")

    def hero(self, sha256):
        """docs_logo.hero() of the test's hero with SHA256, its fetch line kept out of the output."""
        with contextlib.redirect_stdout(io.StringIO()):
            return docs_logo.hero(COMMIT, sha256, self.cache, self.url)

    def test_the_hero_with_its_digest_is_taken(self):
        self.assertEqual(self.hero(hashlib.sha256(HERO.encode("utf-8")).hexdigest()), HERO)

    def test_a_hero_with_another_digest_is_refused(self):
        with self.assertRaises(docs_logo.LogoError):
            self.hero(hashlib.sha256(b"another hero").hexdigest())
        self.assertEqual(os.listdir(self.cache), [])


if __name__ == "__main__":
    unittest.main()

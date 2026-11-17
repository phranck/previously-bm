#!/usr/bin/env python3
"""Tests of docs_icons.py: the icons docs.css names are found once each, each
is written as its custom property holding the icon itself, every icon
docs.css names is in docs-icons.css and pinned in ICONS, an icon is taken
only with its pinned digest, and every layer the first page shows has an icon.

    python3 scripts/build/docs_icons_test.py
"""

import base64
import contextlib
import hashlib
import io
import os
import pathlib
import re
import sys
import tempfile
import unittest

import docs
import docs_icons

sys.path.insert(0, os.path.join(docs_icons.ROOT, "scripts", "gates"))
import depends  # noqa: E402  (beside the gate, which names the layers)

ICON = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><path d="M0 0" opacity="0.2"/></svg>'
WRITTEN = re.compile(r'(--phosphor-[a-z0-9-]+): url\("data:image/svg\+xml;base64,([A-Za-z0-9+/=]+)"\);')


def read(path):
    """The text of the file at PATH."""
    with open(path, encoding="utf-8") as text:
        return text.read()


class NamedIconsTest(unittest.TestCase):
    def test_each_icon_is_found_once_and_nothing_else(self):
        stylesheet = (".a { --icon-mask: var(--phosphor-cube); }\n"
                      ".b { --icon-mask: var(--phosphor-folder-open); color: var(--primary-color); }\n"
                      ".c { --icon-mask: var(--phosphor-cube); }\n")
        self.assertEqual(docs_icons.named_icons(stylesheet), ["cube", "folder-open"])


class IconsCssTest(unittest.TestCase):
    def test_each_icon_is_its_property_holding_the_icon(self):
        written = dict(WRITTEN.findall(docs_icons.icons_css({"house": ICON, "cube": ICON})))
        self.assertEqual(sorted(written), ["--phosphor-cube", "--phosphor-house"])
        self.assertEqual(base64.b64decode(written["--phosphor-house"]).decode("utf-8"), ICON)


class WrittenTest(unittest.TestCase):
    """docs-icons.css is written by docs_icons.py rather than by the build, so
    these say when it has to be run again."""

    def test_every_icon_docs_css_names_is_written(self):
        written = set(name for name, _ in WRITTEN.findall(read(docs_icons.DESTINATION)))
        named = set(docs_icons.PROPERTY % name for name in docs_icons.named_icons(read(docs_icons.STYLESHEET)))
        self.assertEqual(named - written, set(), "run scripts/build/docs_icons.py")

    def test_every_layer_has_its_icon(self):
        stylesheet = read(docs_icons.STYLESHEET)
        missing = [layer for layer in depends.LAYERS if "#%s%s)" % (docs.LAYER_ANCHOR, layer) not in stylesheet]
        self.assertEqual(missing, [])

    def test_icons_pins_exactly_the_icons_docs_css_names(self):
        named = set(docs_icons.named_icons(read(docs_icons.STYLESHEET)))
        self.assertEqual(named - set(docs_icons.ICONS), set(), "add each icon's SHA-256 to ICONS")
        self.assertEqual(set(docs_icons.ICONS) - named, set(), "docs.css no longer names these")


# The icon the pinned fetch is tried with.
NAME = "cube"


class PinnedIconTest(unittest.TestCase):
    """An icon is taken from its release only with its pinned digest."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        source = pathlib.Path(self.folder.name, docs_icons.PHOSPHOR_VERSION, NAME + "-duotone.svg")
        source.parent.mkdir()
        source.write_text(ICON, encoding="utf-8")
        self.url = pathlib.Path(self.folder.name).as_uri() + "/{version}/{name}-duotone.svg"
        self.cache = os.path.join(self.folder.name, "cache")

    def fetched(self, pins):
        """docs_icons.fetched() of NAME with PINS, its fetch line kept out of the output."""
        with contextlib.redirect_stdout(io.StringIO()):
            return docs_icons.fetched(NAME, pins, self.cache, self.url)

    def test_an_icon_with_its_digest_is_taken(self):
        self.assertEqual(self.fetched({NAME: hashlib.sha256(ICON.encode("utf-8")).hexdigest()}), ICON)

    def test_an_icon_with_another_digest_is_refused(self):
        with self.assertRaises(docs_icons.IconError):
            self.fetched({NAME: hashlib.sha256(b"another icon").hexdigest()})

    def test_an_icon_without_a_pin_is_refused(self):
        with self.assertRaises(docs_icons.IconError):
            self.fetched({})


if __name__ == "__main__":
    unittest.main()

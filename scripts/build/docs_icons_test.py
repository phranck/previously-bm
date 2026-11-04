#!/usr/bin/env python3
"""Tests of docs_icons.py: the icons docs.css names are found once each, each
is written as its custom property holding the icon itself, every icon
docs.css names is in docs-icons.css, and every layer the first page shows has
an icon.

    python3 scripts/build/docs_icons_test.py
"""

import base64
import os
import re
import sys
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


if __name__ == "__main__":
    unittest.main()

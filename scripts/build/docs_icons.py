#!/usr/bin/env python3
"""Writes the Phosphor icons the documentation's pages show, in their duotone
weight, as scripts/build/docs-icons.css.

    python3 scripts/build/docs_icons.py

scripts/build/docs.css says where each icon stands and names it there as
var(--phosphor-<name>). This fetches exactly the icons it names from
Phosphor's core package at PHOSPHOR_VERSION and writes each as a custom
property of that name, holding the icon as a data URL. docs.css lays the icon
as a mask over the primary color, so its outline shows in that color and its
filled part, which Phosphor draws at a fifth of the opacity, in a lighter
shade of it. Run this again whenever docs.css names another icon, and commit
what it writes; docs_icons_test.py fails until then.

Only Python's standard library is needed (docs/adr/0008).
"""

import base64
import os
import re
import sys
import urllib.error
import urllib.request

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
STYLESHEET = os.path.join(ROOT, "scripts", "build", "docs.css")
DESTINATION = os.path.join(ROOT, "scripts", "build", "docs-icons.css")

# Phosphor's core package, at the release the icons are taken from.
PHOSPHOR_VERSION = "2.1.1"
ICON_URL = "https://cdn.jsdelivr.net/npm/@phosphor-icons/core@{version}/assets/duotone/{name}-duotone.svg"
# How docs.css names an icon, and the custom property it is written as.
NAMED_ICON = re.compile(r"var\(--phosphor-([a-z0-9-]+)\)")
PROPERTY = "--phosphor-%s"


class IconError(Exception):
    """An icon that couldn't be had, with a message for people."""


def named_icons(stylesheet):
    """The icons the text of STYLESHEET names, each once, sorted."""
    return sorted(set(NAMED_ICON.findall(stylesheet)))


def icons_css(icons):
    """The text of docs-icons.css for ICONS, a mapping from each icon's name
    to the text of its SVG."""
    lines = ["/* Written by scripts/build/docs_icons.py: Phosphor %s's duotone icons that"
             % PHOSPHOR_VERSION, "   scripts/build/docs.css names. */", "", "html {"]
    for name in sorted(icons):
        packed = base64.b64encode(icons[name].encode("utf-8")).decode("ascii")
        lines.append('  %s: url("data:image/svg+xml;base64,%s");' % (PROPERTY % name, packed))
    lines += ["}", ""]
    return "\n".join(lines)


def fetched(name):
    """The text of the duotone icon NAME. Raises IconError where it can't be
    had."""
    url = ICON_URL.format(version=PHOSPHOR_VERSION, name=name)
    try:
        with urllib.request.urlopen(url) as answer:
            return answer.read().decode("utf-8")
    except urllib.error.URLError as error:
        raise IconError("%s: %s" % (url, error.reason)) from error


def main(arguments):
    """Writes the icons (see the module's docstring)."""
    if arguments:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    with open(STYLESHEET, encoding="utf-8") as stylesheet:
        names = named_icons(stylesheet.read())
    try:
        icons = {name: fetched(name) for name in names}
    except IconError as error:
        print("docs_icons: %s" % error, file=sys.stderr)
        return 1
    with open(DESTINATION, "w", encoding="utf-8") as output:
        output.write(icons_css(icons))
    print("%d icons in %s: %s" % (len(icons), os.path.relpath(DESTINATION, ROOT), ", ".join(names)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

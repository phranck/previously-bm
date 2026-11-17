#!/usr/bin/env python3
"""Writes the Phosphor icons the documentation's pages show, in their duotone
weight, as scripts/build/docs-icons.css.

    python3 scripts/build/docs_icons.py

scripts/build/docs.css says where each icon stands and names it there as
var(--phosphor-<name>). This fetches exactly the icons it names from
Phosphor's core package at PHOSPHOR_VERSION, keeps each only with the SHA-256
ICONS pins for it (pinned.py), and writes each as a custom property of that
name, holding the icon as a data URL. docs.css lays the icon as a mask over
the primary color, so its outline shows in that color and its filled part,
which Phosphor draws at a fifth of the opacity, in a lighter shade of it.
Whenever docs.css names another icon, add its digest to ICONS, which
`curl -sL URL | shasum -a 256` gives for its address, run this again, and
commit what it writes; docs_icons_test.py fails until then.

Only Python's standard library is needed (docs/adr/0008).
"""

import base64
import os
import re
import sys

import pinned

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
STYLESHEET = os.path.join(ROOT, "scripts", "build", "docs.css")
DESTINATION = os.path.join(ROOT, "scripts", "build", "docs-icons.css")
# Where fetched icons are kept, in a folder per release, so each is fetched once.
CACHE = os.path.join(ROOT, "build", "docs-icons")

# Phosphor's core package, at the release the icons are taken from.
PHOSPHOR_VERSION = "2.1.1"
ICON_URL = "https://cdn.jsdelivr.net/npm/@phosphor-icons/core@{version}/assets/duotone/{name}-duotone.svg"
# The SHA-256 of each duotone icon docs.css names, at PHOSPHOR_VERSION. An icon
# with any other is refused, and so is an icon docs.css names without one here.
ICONS = {
    "atom": "4e719b925a17415a67f964147f8425cc4ad4d3799a748d996536a9fbdaaf21fd",
    "bandaids": "44cfd45ab02fc488e67ba2144f984634ec0120e7a9b11fae0a897dd8de87ec10",
    "brackets-curly": "c40fecf1305a4783a70370531150e7c94a530f2790bf35972887acb44cdf7e77",
    "browser": "3ef00b237bc4bb131274b22bc341de0fdd332cd966a00c1ee9f588d7418221f9",
    "circuitry": "7d071183a0df4c5fc2053d0bb5d70ecb68f1f394b5ec8baa384c54146ee9f499",
    "cube": "5a4833e706e0d7431e607b930ce22af06fcb8ee29ff05da50cb12701a8e64e5b",
    "desktop-tower": "17a3642c08486c44fd9e594692b07c89e7ef734dbbcf15e2364156ba2ee6e6a2",
    "file-code": "730c27ca9c598f83d7a4bd07fb6b2c18e1930e214fdb70573d4175a9a79a92d2",
    "files": "359d6d0465ad9b0a690a89e5dcbaeafbc83985eb4979140dc24382e48214ad1d",
    "flask": "3a2a8b78037461d9f85645bfdfc1164b3fe9d773e854fe034f96eab9c3494099",
    "folder": "13b80de6bee262ba8d1e1230d9926b1f3df1e25b91430a4d9c2c36e8a456c820",
    "folder-open": "1dffe161c141ddc915ef97be2ca0264f7d1cfb710112a5d51e4b2c86a63e6aae",
    "house": "bd9f3502ab7d63c3cc8a3cf91657e5974188ede3bd1ac7249333d9ce5d0d932f",
    "plugs-connected": "efd9719ae5dc8fac82db613a6dec9b03965893da7c5a70d200d527446ec0bd23",
}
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


def fetched(name, pins=None, cache=CACHE, url=ICON_URL):
    """The text of the duotone icon NAME, fetched from URL into CACHE first
    where it is not there, and kept only with the SHA-256 PINS (ICONS where
    None) holds for it. Raises IconError where PINS holds none for it, or
    where it can't be had or has another digest."""
    sha256 = (ICONS if pins is None else pins).get(name)
    address = url.format(version=PHOSPHOR_VERSION, name=name)
    if sha256 is None:
        raise IconError("docs.css names %s, and ICONS pins no SHA-256 for %s" % (name, address))
    file_name = os.path.basename(address)
    try:
        path = pinned.fetch(address, sha256, os.path.join(cache, PHOSPHOR_VERSION, file_name), file_name)
    except pinned.PinError as error:
        raise IconError(str(error)) from error
    with open(path, encoding="utf-8") as text:
        return text.read()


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

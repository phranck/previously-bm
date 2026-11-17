#!/usr/bin/env python3
"""A file fetched by its address and kept only with its pinned SHA-256.

    import pinned
    path = pinned.fetch(url, sha256, target, name)

A file already at the target with the pinned digest is taken as it is, so
the network is needed only the first time. Any other file there is fetched
again from the address, through any scheme Python's urllib reads, file://
included, and kept only if it has the digest. The firmware for the card
(fetch_firmware.py), the documentation's faces (docs_fonts.py), its icons
(docs_icons.py) and the hero its logo is cut from (docs_logo.py) are fetched
through it.

Only Python's standard library is needed (docs/adr/0008).
"""

import hashlib
import os
import shutil
import tempfile
import urllib.error
import urllib.request

# Bytes read at a time to work out a digest.
READ_SIZE = 1 << 20
# The line a fetch prints, in the build's own words: "  FETCH <name>".
FETCH_LINE = "  FETCH %s"


class PinError(Exception):
    """A file that couldn't be fetched or isn't the pinned one, with a
    message for people."""


def sha256_of(path):
    """The SHA-256 of the file at PATH, as hex."""
    digest = hashlib.sha256()
    with open(path, "rb") as content:
        for block in iter(lambda: content.read(READ_SIZE), b""):
            digest.update(block)
    return digest.hexdigest()


def fetch(url, sha256, target, name):
    """The path TARGET, holding the file at URL with the SHA-256 SHA256:
    the file already there, or fetched first, saying so with NAME. Raises
    PinError where it can't be fetched or has another digest; such a file is
    not kept, and nothing is left behind of it."""
    if os.path.isfile(target) and sha256_of(target) == sha256:
        return target
    folder = os.path.dirname(target)
    os.makedirs(folder, exist_ok=True)
    print(FETCH_LINE % name)
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as partial:
        try:
            with urllib.request.urlopen(url) as answer:
                shutil.copyfileobj(answer, partial)
        except urllib.error.URLError as error:
            partial.close()
            os.remove(partial.name)
            raise PinError("%s: %s" % (url, error.reason)) from error
    if sha256_of(partial.name) != sha256:
        os.remove(partial.name)
        raise PinError("%s is not the file pinned: its SHA-256 isn't %s" % (url, sha256))
    os.replace(partial.name, target)
    return target

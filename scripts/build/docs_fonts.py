#!/usr/bin/env python3
"""The faces the documentation's pages are set in: Inter Tight for the text,
and FiraCode Nerd Font, with its ligatures, for code.

    python3 scripts/build/docs_fonts.py

Each face comes out of an archive pinned by its address and its SHA-256
(ARCHIVES). An archive is fetched once into build/fonts (pinned.py) and
taken from there afterwards, so `make docs` needs the network only the
first time.
scripts/build/docs.py hands the faces to Doxygen, which copies them beside the
pages, together with the @font-face rules face_rules() writes for them;
scripts/build/docs.css sets the pages in their families. Run on its own, this
fetches what is missing and lists the faces.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import os
import shutil
import sys
import tarfile

import pinned

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CACHE = os.path.join(ROOT, "build", "fonts")
# Where the cache keeps the faces taken out of the archives, in a folder per
# archive named by its SHA-256, so a newly pinned archive gives new faces.
FACES_FOLDER = "faces"

# Inter Tight as Fontsource packs it for the web, variable in its weight, and
# FiraCode Nerd Font as Nerd Fonts releases it.
ARCHIVES = {
    "inter-tight": {
        "url": "https://registry.npmjs.org/@fontsource-variable/inter-tight/-/inter-tight-5.3.0.tgz",
        "sha256": "f41e72c42c25f57032c2a0e76c72659df67fe92f88d6850629c77bcd9e199124",
    },
    "firacode-nerd-font": {
        "url": "https://github.com/ryanoasis/nerd-fonts/releases/download/v3.5.1/FiraCode.tar.xz",
        "sha256": "68e3bd6164864b8b514605bc34e3a87ac401c8c48682fcce6478c70263340207",
    },
}

Face = collections.namedtuple("Face", "family style weight archive member")
TEXT_FAMILY = "Inter Tight"
CODE_FAMILY = "FiraCode Nerd Font"
# Inter Tight's whole range of weights in one file per style; FiraCode Nerd
# Font's regular and bold, which code is set in.
VARIABLE_WEIGHTS = "100 900"
FACES = [
    Face(TEXT_FAMILY, "normal", VARIABLE_WEIGHTS, "inter-tight", "package/files/inter-tight-latin-wght-normal.woff2"),
    Face(TEXT_FAMILY, "italic", VARIABLE_WEIGHTS, "inter-tight", "package/files/inter-tight-latin-wght-italic.woff2"),
    Face(CODE_FAMILY, "normal", "400", "firacode-nerd-font", "FiraCodeNerdFont-Regular.ttf"),
    Face(CODE_FAMILY, "normal", "700", "firacode-nerd-font", "FiraCodeNerdFont-Bold.ttf"),
]
# The format a browser is told for each kind of file.
FORMATS = {".woff2": "woff2", ".ttf": "truetype"}


class FontError(Exception):
    """A face that couldn't be had, with a message for people."""


def archive(name, cache=CACHE, archives=None):
    """The path of the archive NAME in CACHE, fetched first where it is not
    there or not the pinned one. Raises FontError where it can't be had or
    is not the pinned one."""
    pin = (archives or ARCHIVES)[name]
    path = os.path.join(cache, os.path.basename(pin["url"]))
    try:
        return pinned.fetch(pin["url"], pin["sha256"], path, os.path.basename(path))
    except pinned.PinError as error:
        raise FontError(str(error)) from error


def face_file(face, cache=CACHE, archives=None):
    """The path of FACE's file in CACHE, taken out of its archive first where
    it is not there. Raises FontError as archive() does, or where the archive
    holds no such file."""
    path = os.path.join(cache, FACES_FOLDER, (archives or ARCHIVES)[face.archive]["sha256"],
                        os.path.basename(face.member))
    if os.path.isfile(path):
        return path
    with tarfile.open(archive(face.archive, cache, archives)) as packed:
        try:
            member = packed.extractfile(face.member)
        except KeyError as error:
            raise FontError("%s holds no %s" % (face.archive, face.member)) from error
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with member, open(path, "wb") as output:
            shutil.copyfileobj(member, output)
    return path


def face_rules(faces):
    """The @font-face rules for FACES, each reading its file from beside the
    stylesheet, as Doxygen copies both."""
    rules = []
    for face in faces:
        name = os.path.basename(face.member)
        rules.append('@font-face {\n  font-family: "%s";\n  font-style: %s;\n  font-weight: %s;\n'
                     '  font-display: swap;\n  src: url("%s") format("%s");\n}\n'
                     % (face.family, face.style, face.weight, name, FORMATS[os.path.splitext(name)[1]]))
    return "\n".join(rules)


def main(arguments):
    """Fetches what is missing and lists the faces (see the module's
    docstring)."""
    if arguments:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        paths = [face_file(face) for face in FACES]
    except FontError as error:
        print("docs_fonts: %s" % error, file=sys.stderr)
        return 1
    for face, path in zip(FACES, paths):
        print("%s %s %s: %s" % (face.family, face.style, face.weight, os.path.relpath(path, ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""The systems the kernel knows, as interface/admin-disks/known_systems.hpp lists them, for the scripts that make a
release's card images and its Imager manifest.

    python3 scripts/build/known_systems.py

The header is the one place the systems are written down (kKnownSystems, kDefaultSystem, kFirstSystemFile); this
reads them from it, so a system added there gets its card image and its Imager entry without more. Run alone, it
prints each system's identifier and name in the order the Imager lists them.
"""

import os
import re
import sys

import check_card

# The header that lists the systems.
SOURCE = os.path.join(check_card.ROOT, "interface", "admin-disks", "known_systems.hpp")
# One system of kKnownSystems: its identifier and its name, the first two fields of its line.
SYSTEM_PATTERN = re.compile(r'\{\.identifier = "([^"]+)", \.name = "([^"]+)"')
# The system a new machine boots, which the Imager lists first.
DEFAULT_PATTERN = re.compile(r'\bkDefaultSystem = "([^"]+)"')
# The file in the card's root that names the system the first start fetches, with its slash.
FIRST_SYSTEM_FILE_PATTERN = re.compile(r'\bkFirstSystemFile = "/([^"]+)"')


class SystemsError(Exception):
    """The header does not say what is looked for, with a message for people."""


def source_text():
    """The header's text."""
    with open(SOURCE, encoding="utf-8") as file:
        return file.read()


def one(pattern, text):
    """The one group of PATTERN's first match in TEXT. Raises SystemsError where it has none."""
    match = pattern.search(text)
    if not match:
        raise SystemsError("%s says nothing that matches %s" % (SOURCE, pattern.pattern))
    return match.group(1)


def systems(text=None):
    """Every system as (identifier, name), in the order the Imager lists them: the default system first, then the
    others as kKnownSystems has them, oldest first. TEXT is the header's text, read when it is not given."""
    text = source_text() if text is None else text
    found = SYSTEM_PATTERN.findall(text)
    default = one(DEFAULT_PATTERN, text)
    if default not in (identifier for identifier, _ in found):
        raise SystemsError("%s names %s as kDefaultSystem, which kKnownSystems does not hold" % (SOURCE, default))
    return sorted(found, key=lambda system: system[0] != default)


def first_system_file(text=None):
    """The name of the file in the card's root that names the system the first start fetches, without its slash.
    TEXT is the header's text, read when it is not given."""
    return one(FIRST_SYSTEM_FILE_PATTERN, source_text() if text is None else text)


def main():
    """Prints each system's identifier and name, a line each, in the Imager's order."""
    for identifier, name in systems():
        print("%s\t%s" % (identifier, name))
    return 0


if __name__ == "__main__":
    sys.exit(main())

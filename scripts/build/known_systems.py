#!/usr/bin/env python3
"""The systems the kernel knows, as interface/admin-disks/known_systems.hpp lists them, for the scripts that make a
release's card images and its Imager manifest.

    python3 scripts/build/known_systems.py

The header is the one place the systems are written down (kKnownSystems, kDefaultSystem); this reads them from it,
so a system added there gets its card image and its Imager entry without more. The mirror the images take each
system's archive from is read from interface/admin-setup/system_fetch.hpp (kSystemSources), where the admin fetches
it from too. Run alone, it prints each system's identifier and name in the order the Imager lists them.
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
# The header that lists where the admin fetches a system's archive from.
SOURCES = os.path.join(check_card.ROOT, "interface", "admin-setup", "system_fetch.hpp")
# The own mirror among kSystemSources: its host and the folder of its archives.
MIRROR_PATTERN = re.compile(r'\{\.host = \{\.name = "([^"]+)"[^}]*\}, \.folder = "([^"]+)", \.path = SystemPath::kMirror\}')
# The address of a system's archive on the mirror, by its host, its folder and the system's identifier, as the
# admin's ArchiveAt() makes it.
MIRROR_ARCHIVE = "https://%s/%s%s.7z"


class SystemsError(Exception):
    """The header does not say what is looked for, with a message for people."""


def source_text(source=SOURCE):
    """The text of the header SOURCE."""
    with open(source, encoding="utf-8") as file:
        return file.read()


def one(pattern, text, source=SOURCE):
    """The groups of PATTERN's first match in TEXT, the text of SOURCE: the one group where PATTERN has one. Raises
    SystemsError where it has none."""
    match = pattern.search(text)
    if not match:
        raise SystemsError("%s says nothing that matches %s" % (source, pattern.pattern))
    return match.group(1) if pattern.groups == 1 else match.groups()


def systems(text=None):
    """Every system as (identifier, name), in the order the Imager lists them: the default system first, then the
    others as kKnownSystems has them, oldest first. TEXT is the header's text, read when it is not given."""
    text = source_text() if text is None else text
    found = SYSTEM_PATTERN.findall(text)
    default = one(DEFAULT_PATTERN, text)
    if default not in (identifier for identifier, _ in found):
        raise SystemsError("%s names %s as kDefaultSystem, which kKnownSystems does not hold" % (SOURCE, default))
    return sorted(found, key=lambda system: system[0] != default)


def mirror_archive(system, text=None):
    """The address of the archive of the system whose identifier is SYSTEM on the own mirror. TEXT is the text of
    SOURCES, read when it is not given."""
    host, folder = one(MIRROR_PATTERN, source_text(SOURCES) if text is None else text, SOURCES)
    return MIRROR_ARCHIVE % (host, folder, system)


def main():
    """Prints each system's identifier and name, a line each, in the Imager's order."""
    for identifier, name in systems():
        print("%s\t%s" % (identifier, name))
    return 0


if __name__ == "__main__":
    sys.exit(main())

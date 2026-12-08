#!/usr/bin/env python3
"""Checks that a staged card has everything the Pis boot and a release needs.

    python3 scripts/build/check_card.py [--release] [FOLDER]

FOLDER is build/card, which "make card" stages, unless given. Each kernel
there must be this tree's version and no test build; the files a board
boots with must be there for each board whose kernel is; and the settings,
notices, Wi-Fi firmware and user folders must be there and not empty, and
the folder config.txt's prefix line names, on or off, must hold the root's
device trees. No file may hold the NeXT agent of the test Pis (#587), and no
kernel the test build's first-start route (#778).
Every file firmware.json lists must have its digest there, apart from the
licence texts taken out of a file. --release also wants both kernels,
built from committed files, and a tree that holds every file a release is
built from as its last commit has it, with each submodule at the revision
its parent pins (release_inputs.py). make card checks every card it stages
with --release (make card-check).
"""

import os
import re
import sys

import kernel_build
import release_inputs
import version
from fetch_firmware import read_manifest
from pinned import sha256_of

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DEFAULT_FOLDER = os.path.join(ROOT, "build", "card")

# Each kernel and its board, which boots with the files firmware.json lists
# for it and the ones the build makes.
KERNELS = {
    "previously-pi4.img": "pi4",  # Pi 4 B, Pi 400
    "previously-pi5.img": "pi5",  # Pi 5, Pi 500, Pi 500+; their firmware is in the EEPROM
}
BUILT_BOOT_FILES = {"pi4": ["armstub8-rpi4.bin"], "pi5": []}

# Files every card has, none of them empty, besides the firmware every
# board uses (firmware.json's entries without boards).
REQUIRED = [
    "config.txt", "cmdline.txt",
    "LICENSE.txt", "README.txt", "guide.md", "wpa_supplicant.conf.example",
    "licenses/README.txt", "licenses/previous.txt", "licenses/slirp.txt", "licenses/zlib.txt",
    "licenses/GPL-2.0.txt", "licenses/newlib.txt", "licenses/libgloss.txt",
    "licenses/GCC-Runtime.txt", "licenses/stb_truetype.txt", "licenses/GUST-FONT-LICENSE.txt", "licenses/mame-i860.txt",
    "licenses/mbedtls.txt", "licenses/MPL-2.0.txt", "licenses/lzma-sdk.txt",
    "disks/README.txt", "roms/README.txt", "roms/ND_step1_v43.BIN",
]

# The NeXTdimension ROM every card carries, with its pinned digest.
DIMENSION_ROM = "roms/ND_step1_v43.BIN"
DIMENSION_ROM_SHA256 = "46dea61c6c5278ad324c7a804a792f163e79bdf5a2ecc3c02d058f2d1605cb92"

# Notices copied from the sources the kernels are built with, which must be
# those sources'.
COPIED_NOTICES = {
    "licenses/newlib.txt": "third_party/circle-stdlib/libs/circle-newlib/COPYING.NEWLIB",
    "licenses/libgloss.txt": "third_party/circle-stdlib/libs/circle-newlib/COPYING.LIBGLOSS",
    "licenses/mbedtls.txt": "third_party/circle-stdlib/libs/mbedtls/LICENSE",
}

# config.txt's prefix line, on (os_prefix=kernel/) or off (#os_prefix=kernel),
# which names the folder of the second kernel (card/config.txt, and
# kPrefixLineOn and kPrefixLineOff in interface/admin-kernel/kernel_place.hpp).
# The folder must hold the device trees the root does in both cases, because a
# kernel install turns the line on. The group is the folder's name.
OS_PREFIX = re.compile(r"^#?os_prefix=([^/\s]+)/?$", re.MULTILINE)
DEVICE_TREE_SUFFIX = ".dtb"
# The line for a kernel whose banner names a build of uncommitted changes,
# which a release refuses. The value is the kernel's name.
DIRTY_KERNEL = "%s was built with uncommitted changes (-dirty)"
# The option that checks the card as a release.
RELEASE_OPTION = "--release"
# The name of the NeXTSTEP agent the test Pis run for the Mac's tests (`AGENT_NAME` in tests/pi/nextagent.py, which
# nextagent_test.py holds to this one): `nextagent`. Its source, its program at /usr/local/bin/nextagent, its hello
# line and the line of /etc/rc.local that starts it all contain it, so a disk image the agent is installed on does too.
# The agent is a development aid of the test Pis and never part of a release (#587), so no file on a card may hold it.
AGENT_MARKER = b"nextagent"
# The line for a file of the card that holds AGENT_MARKER. The value is the file's path on the card.
AGENT_ON_CARD = "%s holds the NeXT agent of the test Pis (tests/pi/nextagent), which no release carries"
# The test build's route that starts a card's first start without a card written anew (kPathFirstSystem in
# interface/admin-test/test_routes.cpp, which check_card_test.py holds to this one).
FIRST_SYSTEM_ROUTE = b"/api/test/first-system"
# The test build's route that reads a fetched system's disk back from the card whole (kPathSystemDigest in the same
# file, which check_card_test.py holds to this one).
SYSTEM_DIGEST_ROUTE = b"/api/test/system-digest"
# The test build's routes that no kernel on a card may hold the path of, as only a test build has them, as the NeXT
# agent.
TEST_ONLY_ROUTES = (FIRST_SYSTEM_ROUTE, SYSTEM_DIGEST_ROUTE)
# The line for a kernel of the card that holds one of TEST_ONLY_ROUTES. The values are the kernel's name and the route.
TEST_ROUTE_IN_KERNEL = "%s holds the test build's route %s, which no release carries"
# How much of a file the search for AGENT_MARKER reads at once: `1048576` bytes (1 MiB), so a disk image of
# gigabytes is searched without being held whole.
SEARCH_CHUNK_BYTES = 1048576


def has_content(path):
    """True if PATH is a file that isn't empty."""
    return os.path.isfile(path) and os.path.getsize(path) > 0


def holds_marker(path, marker):
    """True if the file PATH contains the bytes MARKER, read SEARCH_CHUNK_BYTES at a time with the end of each chunk
    kept, so a MARKER across two chunks is found."""
    kept = b""
    with open(path, "rb") as file:
        while True:
            chunk = file.read(SEARCH_CHUNK_BYTES)
            if not chunk:
                return False
            if marker in kept + chunk:
                return True
            kept = chunk[-(len(marker) - 1):]


def agent_problems(folder):
    """An AGENT_ON_CARD line for every file under FOLDER that holds AGENT_MARKER, by its path on the card."""
    problems = []
    for parent, folders, files in os.walk(folder):
        folders.sort()
        for name in sorted(files):
            path = os.path.join(parent, name)
            if holds_marker(path, AGENT_MARKER):
                problems.append(AGENT_ON_CARD % os.path.relpath(path, folder))
    return problems


def boot_files(firmware, board):
    """The files BOARD boots with besides its kernel, from the FIRMWARE list
    and the build."""
    return [entry["card"] for entry in firmware["files"] if board in entry.get("boards", [])] + BUILT_BOOT_FILES[board]


def check(folder, release):
    """Every problem of the card in FOLDER, as lines for people. Where
    RELEASE is true, also a missing kernel, a kernel built from uncommitted
    changes, and every problem release_inputs.problems() finds in the
    tree."""
    problems = []
    firmware = read_manifest()
    shared = [entry["card"] for entry in firmware["files"] if "boards" not in entry]
    for name in REQUIRED + shared:
        path = os.path.join(folder, name)
        if not os.path.isfile(path):
            problems.append("Missing: " + name)
        elif not has_content(path):
            problems.append("Empty: " + name)
    rom = os.path.join(folder, DIMENSION_ROM)
    if has_content(rom) and sha256_of(rom) != DIMENSION_ROM_SHA256:
        problems.append("%s is not the pinned NeXTdimension ROM" % DIMENSION_ROM)
    notices = os.path.join(folder, "licenses")
    for name in sorted(os.listdir(notices)) if os.path.isdir(notices) else []:
        if name.endswith(".txt") and not has_content(os.path.join(notices, name)):
            problems.append("Empty: licenses/" + name)
    for entry in firmware["files"]:
        path = os.path.join(folder, entry["card"])
        if "section" not in entry and has_content(path) and sha256_of(path) != entry["sha256"]:
            problems.append("%s is not the file firmware.json lists" % entry["card"])
    for copy, source in COPIED_NOTICES.items():
        copied, original = os.path.join(folder, copy), os.path.join(ROOT, source)
        if os.path.isfile(copied) and os.path.isfile(original):
            with open(copied, "rb") as one, open(original, "rb") as other:
                if one.read() != other.read():
                    problems.append("%s differs from %s" % (copy, source))
    config = os.path.join(folder, "config.txt")
    prefixes = set(OS_PREFIX.findall(open(config, encoding="utf-8").read())) if os.path.isfile(config) else set()
    trees = [name for name in sorted(os.listdir(folder)) if name.endswith(DEVICE_TREE_SUFFIX)] if os.path.isdir(folder) else []
    for prefix in sorted(prefixes):
        for name in trees:
            copy = os.path.join(folder, prefix, name)
            if not has_content(copy) or sha256_of(copy) != sha256_of(os.path.join(folder, name)):
                problems.append("Missing or not the root's (config.txt's prefix line names %s/): %s/%s" % (prefix, prefix, name))
    banner = ("Previously %s (%s," % (version.RELEASE, version.commit())).encode()
    found = 0
    for kernel, board in KERNELS.items():
        path = os.path.join(folder, kernel)
        if not has_content(path):
            if release:
                problems.append("Missing or empty: " + kernel)
            continue
        found += 1
        with open(path, "rb") as image:
            content = image.read()
        if banner not in content:
            problems.append('%s is not "%s ...": build it again' % (kernel, banner.decode()))
        if release and kernel_build.dirty_banner(content):
            problems.append(DIRTY_KERNEL % kernel)
        if kernel_build.is_test_build(content):
            problems.append("%s is a test build (PRVSLY_TEST_API=1): build it again without" % kernel)
        for route in TEST_ONLY_ROUTES:
            if route in content:
                problems.append(TEST_ROUTE_IN_KERNEL % (kernel, route.decode()))
        for name in boot_files(firmware, board):
            if not has_content(os.path.join(folder, name)):
                problems.append("Missing or empty (the %s boots with it): %s" % (kernel, name))
    if found == 0:
        problems.append("Missing: a kernel (%s)" % ", ".join(KERNELS))
    problems.extend(agent_problems(folder))
    if release:
        problems.extend(release_inputs.problems(sorted(set(KERNELS.values()))))
    return problems


def main(arguments):
    """Checks the card ARGUMENTS name and says what it found."""
    release = RELEASE_OPTION in arguments
    rest = [argument for argument in arguments if argument != RELEASE_OPTION]
    if len(rest) > 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    folder = os.path.abspath(rest[0] if rest else DEFAULT_FOLDER)
    if not os.path.isdir(folder):
        print("No card at " + folder, file=sys.stderr)
        return 2
    problems = check(folder, release)
    for problem in problems:
        print(problem)
    if problems:
        print("The card in %s is not complete." % folder, file=sys.stderr)
        return 1
    print("The card in %s is complete." % folder)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

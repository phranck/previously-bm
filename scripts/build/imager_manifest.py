#!/usr/bin/env python3
"""Writes the list Raspberry Pi Imager reads a release's card images from.

    python3 scripts/build/imager_manifest.py FOLDER MANIFEST

FOLDER holds the compressed card images, one per known system
(card_image.py), and MANIFEST is the file to write, named MANIFEST_NAME in a
release. The Imager opens such a file as its list of systems when it is
double-clicked, or with `--repo <URL>`, as it does the Linux version's
previously.rpi-imager-manifest. The list has an entry for every system
(known_systems.py) on the Pi 5 and one on the Pi 4, the default system first,
with the boards as Raspberry Pi's own list (OFFICIAL) describes them. Each
entry names the system's image of the release RELEASE (version.py) with the
size and the SHA-256 the Imager checks what it wrote against. Its INIT_FORMAT
lets the Imager write its customization as cloud-init files, of which the
first start reads the Wi-Fi network (core/network/imager_network.hpp).
"""

import datetime
import hashlib
import json
import lzma
import os
import sys
import urllib.request

import card_image
import known_systems
import version

# The name a release gives the list, beside the image (release.py). The Imager opens a file of this type as its list.
MANIFEST_NAME = "previously-bm.rpi-imager-manifest"
# Where a file of a release is, by the release's number and the file's name.
RELEASE_ASSET = "https://github.com/phranck/previously-bm/releases/download/v%s/%s"
# The boards the image starts on, by the tag Raspberry Pi's own list gives each, in the order the Imager lists them:
# `pi5-64bit` for the Pi 5, 500 and 500+, `pi4-64bit` for the Pi 4 B and 400 (check_card.KERNELS).
BOARD_TAGS = ["pi5-64bit", "pi4-64bit"]
# What the Imager shows as an entry's name, with the system's name.
NAME = "Previously with %s"
# What the Imager shows below the name, with the release's number and the system's name.
DESCRIPTION = "Previously %s on bare metal. The first start fetches %s from archive.org."
# The Imager's customization format: `cloudinit`, which every Imager since 1.x writes as files in the card's root,
# among them network-config with the Wi-Fi network. Imager 2 also knows `rpi-preseed`, which Imager 1 does not, and
# an Imager drops an entry whose format it does not know.
INIT_FORMAT = "cloudinit"
# Raspberry Pi's own list, which the Imager reads when nothing else is named. The boards and their pictures are
# taken from there, so the Imager shows them as it shows them for Raspberry Pi OS.
OFFICIAL = "https://downloads.raspberrypi.com/os_list_imagingutility_v4.json"
# How long the fetch of OFFICIAL may take: `60` seconds.
OFFICIAL_TIMEOUT_SECONDS = 60
# How much of the image is unpacked at a time while it is measured: `4194304` bytes (4 MiB).
CHUNK_BYTES = 4194304
# The indentation of the written list: `2` spaces, as the Linux version's.
JSON_INDENT = 2


def unpacked(image):
    """The size in bytes and the SHA-256 as hex of the image IMAGE (an .img.xz) once unpacked, which is what the
    Imager writes and checks."""
    digest = hashlib.sha256()
    size = 0
    with lzma.open(image) as reading:
        while chunk := reading.read(CHUNK_BYTES):
            digest.update(chunk)
            size += len(chunk)
    return size, digest.hexdigest()


def boards(official):
    """The boards of BOARD_TAGS as OFFICIAL, Raspberry Pi's own list read as JSON, describes them, in its order."""
    return [device for device in official["imager"]["devices"] if set(device.get("tags", ())) & set(BOARD_TAGS)]


def wanted(folder, system, release):
    """What the entries of the system whose identifier is SYSTEM have to say about its image in the folder FOLDER, of
    the release RELEASE: the address, both sizes, the digest and INIT_FORMAT."""
    image = os.path.join(folder, card_image.image_name(system))
    size, digest = unpacked(image)
    return {"url": RELEASE_ASSET % (release, card_image.image_name(system)), "extract_size": size,
            "extract_sha256": digest, "image_download_size": os.path.getsize(image), "init_format": INIT_FORMAT}


def listing(folder, official, date, release=version.RELEASE):
    """The list for the images in the folder FOLDER of the release RELEASE, dated DATE (YYYY-MM-DD): the boards of
    OFFICIAL and, for every system in known_systems.systems()'s order, an entry for each of BOARD_TAGS, each with
    that board's picture from OFFICIAL as its icon. The Imager has no field that makes an entry the default: it lists
    the entries for the chosen board in the list's order and marks the first as "(Recommended)"
    (OSListModel::markRecommendedIn() in src/oslistmodel.cpp of rpi-imager v2.0.12), so the default system, which
    known_systems.systems() gives first, is the recommended one on every board. Its sorting by architecture keeps that
    order, since no entry names an architecture (applyArchitectureSorting() in src/oslistparser.cpp)."""
    devices = boards(official)
    icons = {tag: device.get("icon", "") for device in devices for tag in device.get("tags", ())}
    entries = []
    for system, name in known_systems.systems():
        image = wanted(folder, system, release)
        entries.extend({
            "name": NAME % name,
            "description": DESCRIPTION % (release, name),
            "icon": icons.get(tag, ""),
            "url": image["url"],
            "extract_size": image["extract_size"],
            "extract_sha256": image["extract_sha256"],
            "image_download_size": image["image_download_size"],
            "release_date": date,
            "init_format": INIT_FORMAT,
            "devices": [tag],
        } for tag in BOARD_TAGS)
    return {"imager": {"devices": devices}, "os_list": entries}


def problems(manifest, folder, release=version.RELEASE):
    """Every way the list in the file MANIFEST fails to name the images in the folder FOLDER of the release RELEASE,
    as lines for people: an entry missing for a system on one of BOARD_TAGS, or one whose address, sizes, digest or
    INIT_FORMAT are not its image's."""
    with open(manifest, encoding="utf-8") as file:
        entries = json.load(file).get("os_list", [])
    found = []
    for system, name in known_systems.systems():
        expected = wanted(folder, system, release)
        for tag in BOARD_TAGS:
            entry = next((entry for entry in entries
                          if entry.get("devices") == [tag] and entry.get("name") == NAME % name), None)
            if entry is None:
                found.append("%s has no entry for %s on %s" % (MANIFEST_NAME, system, tag))
                continue
            found.extend("%s's entry for %s on %s has %s %r, not %r" % (MANIFEST_NAME, system, tag, key,
                                                                        entry.get(key), value)
                         for key, value in expected.items() if entry.get(key) != value)
    return found


def text(written):
    """The list WRITTEN as the file's text: JSON indented by JSON_INDENT, ending in a newline."""
    return json.dumps(written, indent=JSON_INDENT) + "\n"


def official_list():
    """Raspberry Pi's own list, OFFICIAL, read as JSON."""
    with urllib.request.urlopen(OFFICIAL, timeout=OFFICIAL_TIMEOUT_SECONDS) as answer:
        return json.load(answer)


def write_manifest(folder, manifest):
    """Writes the list for the images in the folder FOLDER to MANIFEST, dated today in UTC, with the boards from
    OFFICIAL."""
    today = datetime.datetime.now(datetime.timezone.utc).date().isoformat()
    with open(manifest, "w", encoding="utf-8") as file:
        file.write(text(listing(folder, official_list(), today)))


def main(arguments):
    """Writes the list ARGUMENTS name (see the module's docstring) and prints it."""
    if len(arguments) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    write_manifest(*arguments)
    with open(arguments[1], encoding="utf-8") as file:
        print(file.read(), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

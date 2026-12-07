#!/usr/bin/env python3
"""Writes the list Raspberry Pi Imager reads a release's card image from.

    python3 scripts/build/imager_manifest.py IMAGE MANIFEST

IMAGE is the compressed card image (card_image.py), and MANIFEST the file to
write, named MANIFEST_NAME in a release. The Imager opens such a file as its
list of systems when it is double-clicked, or with `--repo <URL>`, as it does
the Linux version's previously.rpi-imager-manifest. The list has an entry for
the Pi 5 and one for the Pi 4, both for the same image, with the boards as
Raspberry Pi's own list (OFFICIAL) describes them. Each entry names the image
of the release RELEASE (version.py) with the size and the SHA-256 the Imager
checks what it wrote against. Its INIT_FORMAT tells the Imager to ask nothing
about a hostname, a user or Wi-Fi, because the kernel reads none of the files
the Imager would write for them.
"""

import datetime
import hashlib
import json
import lzma
import os
import sys
import urllib.request

import card_image
import version

# The name a release gives the list, beside the image (release.py). The Imager opens a file of this type as its list.
MANIFEST_NAME = "previously-bm.rpi-imager-manifest"
# Where a file of a release is, by the release's number and the file's name.
RELEASE_ASSET = "https://github.com/phranck/previously-bm/releases/download/v%s/%s"
# The boards the image starts on, by the tag Raspberry Pi's own list gives each, in the order the Imager lists them:
# `pi5-64bit` for the Pi 5, 500 and 500+, `pi4-64bit` for the Pi 4 B and 400 (check_card.KERNELS).
BOARD_TAGS = ["pi5-64bit", "pi4-64bit"]
# What the Imager shows as the system's name.
NAME = "Previously"
# What the Imager shows below the name, with the release's number.
DESCRIPTION = "Previously %s on bare metal, with no operating system underneath"
# The Imager's customization format for a system that takes none: `none`, its default since Imager 2. Imager 1
# assumes `systemd` where the field is missing, so the list names it.
INIT_FORMAT = "none"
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


def listing(image, official, date, release=version.RELEASE):
    """The list for the image IMAGE of the release RELEASE, dated DATE (YYYY-MM-DD): the boards of OFFICIAL and an
    entry for each of BOARD_TAGS, each with that board's picture from OFFICIAL as its icon."""
    size, digest = unpacked(image)
    devices = boards(official)
    icons = {tag: device.get("icon", "") for device in devices for tag in device.get("tags", ())}
    return {
        "imager": {"devices": devices},
        "os_list": [{
            "name": NAME,
            "description": DESCRIPTION % release,
            "icon": icons.get(tag, ""),
            "url": RELEASE_ASSET % (release, card_image.IMAGE_NAME),
            "extract_size": size,
            "extract_sha256": digest,
            "image_download_size": os.path.getsize(image),
            "release_date": date,
            "init_format": INIT_FORMAT,
            "devices": [tag],
        } for tag in BOARD_TAGS],
    }


def problems(manifest, image, release=version.RELEASE):
    """Every way the list in the file MANIFEST fails to name the image IMAGE of the release RELEASE, as lines for
    people: an entry missing for one of BOARD_TAGS, or one whose address, sizes, digest or INIT_FORMAT are not
    IMAGE's."""
    with open(manifest, encoding="utf-8") as file:
        entries = json.load(file).get("os_list", [])
    size, digest = unpacked(image)
    wanted = {"url": RELEASE_ASSET % (release, card_image.IMAGE_NAME), "extract_size": size, "extract_sha256": digest,
              "image_download_size": os.path.getsize(image), "init_format": INIT_FORMAT}
    found = []
    for tag in BOARD_TAGS:
        entry = next((entry for entry in entries if entry.get("devices") == [tag]), None)
        if entry is None:
            found.append("%s has no entry for %s" % (MANIFEST_NAME, tag))
            continue
        found.extend("%s's entry for %s has %s %r, not %r" % (MANIFEST_NAME, tag, key, entry.get(key), value)
                     for key, value in wanted.items() if entry.get(key) != value)
    return found


def text(written):
    """The list WRITTEN as the file's text: JSON indented by JSON_INDENT, ending in a newline."""
    return json.dumps(written, indent=JSON_INDENT) + "\n"


def official_list():
    """Raspberry Pi's own list, OFFICIAL, read as JSON."""
    with urllib.request.urlopen(OFFICIAL, timeout=OFFICIAL_TIMEOUT_SECONDS) as answer:
        return json.load(answer)


def write_manifest(image, manifest):
    """Writes the list for the image IMAGE to MANIFEST, dated today in UTC, with the boards from OFFICIAL."""
    today = datetime.datetime.now(datetime.timezone.utc).date().isoformat()
    with open(manifest, "w", encoding="utf-8") as file:
        file.write(text(listing(image, official_list(), today)))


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

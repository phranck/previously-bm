#!/usr/bin/env python3
"""Writes the OS list Raspberry Pi Imager reads Previously's image from, and
the picture of each board beside it.

    python3 image/os_list.py IMAGE --into DIRECTORY --release-date YYYY-MM-DD
        (--devices FILE | --fetch-devices) --devices-sha256 HEX

Everything the list says comes from what it is given, so one image, one device
list and one date always give the same list, byte for byte. The boards come
from Raspberry Pi's own list (OFFICIAL): a reviewed copy of it in FILE, or the
list fetched from its own host. Either is taken only with the SHA-256 HEX, so
a list that changed upstream is refused rather than written. The list must
name each board of BOARDS on exactly one device, and every device in it must
have a name and a list of tags. The release date is the release's, given by
whoever cuts it, never the day the list happens to be written.

The Imager customises an image, which is how it sets the user, the hostname
and the Wi-Fi, only where a list says how (rpi-imager
doc/os_customisation_formats.md). It opens such a list when the file is
double-clicked, and reads one when it is started with `--repo <URL>`. The
release attaches this one beside the image, so
`releases/latest/download/previously.rpi-imager-manifest` is always the
newest.

The list has an entry for each board, both for the same image. The Imager
shows only the entries whose devices carry a tag of the board chosen a step
before, so each board appears with its own drawing, the one the admin shows
for it.

The list names the image of its own release rather than the newest one, so the
digest it carries always belongs to the image it names. Which release that is
comes from `packaging/build.py`, which reads it out of the service.
"""

import argparse
import datetime
import hashlib
import importlib.util
import json
import lzma
import pathlib
import re
import subprocess
import sys
import urllib.parse
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
ADMIN = HERE.parent / "admin"
PACKAGING = ADMIN / "packaging"

#: Where the admin keeps its drawing of each board, as `board-<name>.svg`: the
#: interface's pictures, in the submodule previously-admin.
PARTS = HERE.parent / "previously-admin" / "web" / "parts"

#: What the release attaches the image and the list as, the same in every
#: release, so an address under releases/latest/download is always the newest.
#: The list carries the type Raspberry Pi Imager opens as its list with a
#: double click (rpi-imager src/main.cpp), so nobody needs a terminal, and the
#: same file works with --repo. Each board's picture goes beside them as ICON.
ASSET = "previously-raspberry-pi.img.xz"
LIST = "previously.rpi-imager-manifest"
ICON = "previously-%s.png"

#: Where a file of a given release is, by its tag and the file's name.
RELEASE_ASSET = "https://github.com/phranck/previously/releases/download/v%s/%s"

#: The boards the image starts on, by the tag Raspberry Pi's own list gives
#: each, and the name of its drawing among PARTS. In the order the Imager
#: lists them.
BOARDS = {"pi5-64bit": "pi5", "pi4-64bit": "pi4"}

#: How many pixels a side a picture is: the drawing at twice its width, so
#: its pixels stay square, in a square like the Imager's own pictures.
ICON_SIDE = 144

#: The customisation Raspberry Pi OS trixie is given in Raspberry Pi's own
#: list, which the image keeps because it is Raspberry Pi OS Lite underneath.
INIT_FORMAT = "cloudinit-rpi"

#: Raspberry Pi's own list, which the Imager reads when nothing else is named.
#: The boards are taken from there, so the Imager shows them as it shows them
#: for Raspberry Pi OS.
OFFICIAL = "https://downloads.raspberrypi.com/os_list_imagingutility_v4.json"

#: The scheme and host a fetched list must come from, after every redirect.
#: Anything else is refused before its bytes are read.
OFFICIAL_SCHEME = "https"
OFFICIAL_HOST = "downloads.raspberrypi.com"

#: How long fetching OFFICIAL may wait for its host, in seconds: `60`.
FETCH_TIMEOUT_SECONDS = 60

#: How a SHA-256 is written: 64 lowercase hexadecimal digits.
SHA256_TEXT = re.compile(r"[0-9a-f]{64}")

#: How much of the image to unpack at a time while it is measured.
CHUNK_BYTES = 4 * 1024 * 1024


class ListError(Exception):
    """A device list or a date the OS list can't be written from, with a
    message for people."""


def release():
    """@returns str, the release this tree is, as `packaging/build.py` reads
    it out of the service."""
    spec = importlib.util.spec_from_file_location("build", PACKAGING / "build.py")
    build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build)
    return build.release()


def unpacked(image):
    """What the image is once the Imager has unpacked it.

    @param image - pathlib.Path of the .img.xz.
    @returns (int, str): its size in bytes and its SHA-256 as hex, which is
      what the Imager checks what it wrote against.
    """
    digest = hashlib.sha256()
    size = 0
    with lzma.open(image) as reading:
        while True:
            chunk = reading.read(CHUNK_BYTES)
            if not chunk:
                break
            digest.update(chunk)
            size += len(chunk)
    return size, digest.hexdigest()


def well_formed(device):
    """Whether one record of a device list is a device the Imager can show.

    @param device - Anything the list's `imager.devices` holds.
    @returns bool, True for an object with a name that is text and is not
      empty, and with tags that are a list of text, which may be empty.
    """
    return (isinstance(device, dict)
            and isinstance(device.get("name"), str) and bool(device["name"])
            and isinstance(device.get("tags"), list)
            and all(isinstance(tag, str) for tag in device["tags"]))


def boards_of(official):
    """The devices of Raspberry Pi's own list that the image is for.

    @param official - Raspberry Pi's own list, as JSON reads it.
    @returns list of dict, each device that carries a tag of BOARDS, in the
      list's order: one for each board.
    @raises ListError where the list has no `imager.devices`, where a record
      in it is not a device (well_formed()), or where a board's tag is on no
      device, on more than one, or on a device with another board's tag.
    """
    imager = official.get("imager") if isinstance(official, dict) else None
    devices = imager.get("devices") if isinstance(imager, dict) else None
    if not isinstance(devices, list):
        raise ListError("the device list has no imager.devices")
    for index, device in enumerate(devices):
        if not well_formed(device):
            raise ListError("device %d of the device list has no name or no list of tags" % index)
    chosen = [device for device in devices if set(device["tags"]) & set(BOARDS)]
    for tag in BOARDS:
        carrying = [device["name"] for device in chosen if tag in device["tags"]]
        if len(carrying) != 1:
            raise ListError("the device list has %d devices with the tag %s, "
                            "and the image needs exactly one" % (len(carrying), tag))
    if len(chosen) != len(BOARDS):
        raise ListError("a device of the device list carries the tags of two boards")
    return chosen


def listing(image, official, date):
    """The OS list for one image.

    @param image - pathlib.Path of the .img.xz.
    @param official - Raspberry Pi's own list, as JSON reads it.
    @param date - str, the release date as YYYY-MM-DD.
    @returns dict, what goes into LIST: an entry for each of BOARDS, and those
      boards as Raspberry Pi's own list describes them.
    @raises ListError as boards_of() does.
    """
    devices = boards_of(official)
    size, digest = unpacked(image)
    version = release()
    return {
        "imager": {"devices": devices},
        "os_list": [{
            "name": "Previously",
            "description": "Raspberry Pi OS Lite with Previously %s and NeXTSTEP 3.3"
                           % version,
            "icon": RELEASE_ASSET % (version, ICON % board),
            "url": RELEASE_ASSET % (version, ASSET),
            "extract_size": size,
            "extract_sha256": digest,
            "image_download_size": image.stat().st_size,
            "release_date": date,
            "init_format": INIT_FORMAT,
            "devices": [tag],
        } for tag, board in BOARDS.items()],
    }


def squared(drawing):
    """A board's drawing in a square of ICON_SIDE pixels.

    @param drawing - str, the SVG as PARTS holds it.
    @returns str, the same SVG with only the size on its root changed. The
      viewBox stays, and SVG fits a viewBox into a box of another shape whole
      and in the middle unless told otherwise, so the drawing keeps its
      proportions with room above and below.
    """
    root = re.search(r"<svg[^>]*>", drawing).group(0)
    sized = re.sub(r'\bwidth="[^"]*"', 'width="%d"' % ICON_SIDE, root, count=1)
    sized = re.sub(r'\bheight="[^"]*"', 'height="%d"' % ICON_SIDE, sized, count=1)
    return drawing.replace(root, sized, 1)


def rendered(drawing, into):
    """Writes a squared drawing as a PNG, with rsvg-convert.

    @param drawing - pathlib.Path of the SVG.
    @param into - pathlib.Path of the PNG.
    """
    subprocess.run(["rsvg-convert", "--format", "png", "--output", str(into)],
                   input=squared(drawing.read_text(encoding="utf-8")).encode("utf-8"),
                   check=True)


def checked(data, sha256):
    """A device list, once its bytes are the ones reviewed.

    @param data - bytes of the list as it was read or fetched.
    @param sha256 - str, the SHA-256 of the reviewed list.
    @returns dict, the list as JSON reads it.
    @raises ListError where its SHA-256 is another or it is not JSON.
    """
    actual = hashlib.sha256(data).hexdigest()
    if actual != sha256:
        raise ListError("the device list's SHA-256 is %s, not %s: "
                        "review the list and give its digest" % (actual, sha256))
    try:
        return json.loads(data)
    except ValueError as error:
        raise ListError("the device list is not JSON: %s" % error) from error


def fetched_devices(url=OFFICIAL):
    """Raspberry Pi's own list, fetched from its host.

    @param url - str, where it is fetched from, OFFICIAL by default.
    @returns bytes, the list as it came.
    @raises ListError where it can't be had, or where its answer comes from
      anything but OFFICIAL_SCHEME and OFFICIAL_HOST once the redirects are
      followed, which is checked before a byte of it is read.
    """
    try:
        with urllib.request.urlopen(url, timeout=FETCH_TIMEOUT_SECONDS) as answer:
            final = urllib.parse.urlsplit(answer.geturl())
            if final.scheme != OFFICIAL_SCHEME or final.hostname != OFFICIAL_HOST:
                raise ListError("the device list came from %s://%s, not from %s://%s"
                                % (final.scheme, final.hostname, OFFICIAL_SCHEME, OFFICIAL_HOST))
            return answer.read()
    except OSError as error:
        raise ListError("%s: %s" % (url, error)) from error


def sha256_argument(text):
    """Reads --devices-sha256.

    @param text - str, as it was given.
    @returns str, the same.
    @raises argparse.ArgumentTypeError where it is not 64 lowercase
      hexadecimal digits (SHA256_TEXT).
    """
    if not SHA256_TEXT.fullmatch(text):
        raise argparse.ArgumentTypeError(
            "%r is not a SHA-256 of 64 lowercase hexadecimal digits" % text)
    return text


def date_argument(text):
    """Reads --release-date.

    @param text - str, as it was given.
    @returns str, the same.
    @raises argparse.ArgumentTypeError where it is not a date of the calendar
      written YYYY-MM-DD.
    """
    try:
        date = datetime.date.fromisoformat(text)
    except ValueError:
        date = None
    if date is None or date.isoformat() != text:
        raise argparse.ArgumentTypeError("%r is not a date written YYYY-MM-DD" % text)
    return text


def written(image, data, sha256, date):
    """The text of LIST.

    @param image - pathlib.Path of the .img.xz.
    @param data - bytes of Raspberry Pi's own list.
    @param sha256 - str, the SHA-256 DATA must have.
    @param date - str, the release date as YYYY-MM-DD.
    @returns str, the list as JSON with two spaces a level and a line end.
    @raises ListError as checked() and listing() do.
    """
    return json.dumps(listing(image, checked(data, sha256), date), indent=2) + "\n"


def main(arguments=None):
    """Writes the list and the pictures (see the module's docstring).

    @param arguments - list of str, the command line after the program, or
      None for the one it was started with.
    @returns int, 0 once written, 1 where the device list is refused, in which
      case nothing is written.
    """
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image", type=pathlib.Path, help="the .img.xz the release carries")
    parser.add_argument("--into", type=pathlib.Path, required=True,
                        help="the directory to write the list and the pictures into")
    parser.add_argument("--release-date", type=date_argument, required=True,
                        help="the date of the release, YYYY-MM-DD")
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--devices", type=pathlib.Path,
                        help="a reviewed copy of Raspberry Pi's own list")
    source.add_argument("--fetch-devices", action="store_true",
                        help="fetch Raspberry Pi's own list from %s" % OFFICIAL)
    parser.add_argument("--devices-sha256", type=sha256_argument, required=True,
                        help="the SHA-256 the device list must have")
    arguments = parser.parse_args(arguments)

    try:
        data = arguments.devices.read_bytes() if arguments.devices else fetched_devices()
        text = written(arguments.image, data, arguments.devices_sha256, arguments.release_date)
    except (ListError, OSError) as error:
        print("os_list: %s" % error, file=sys.stderr)
        return 1
    arguments.into.mkdir(parents=True, exist_ok=True)
    (arguments.into / LIST).write_text(text, encoding="utf-8")
    for board in BOARDS.values():
        rendered(PARTS / ("board-%s.svg" % board), arguments.into / (ICON % board))
    # Into the log as well, so a release says what it lists without anybody
    # downloading anything.
    print("wrote %s and %d pictures into %s from the device list with SHA-256 %s\n%s"
          % (LIST, len(BOARDS), arguments.into, arguments.devices_sha256, text))
    return 0


if __name__ == "__main__":
    sys.exit(main())

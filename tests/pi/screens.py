#!/usr/bin/env python3
"""Tells what a screenshot of the NeXT's screen shows.

screens.json beside this file names parts of NeXTSTEP's screen by the
SHA-1 of their pixels. An entry is compared at its fixed region, or its
template is found wherever it stands. This is the one place that reads it and
compares a screenshot (a binary PPM, core/screenshot/screenshot.h) against it,
for tests/pi/testloop.py, tests/pi/dialogwatch.py and tests/desktop/run.py.

    screens.py shows NAME FILE.ppm

exits 0 if FILE.ppm shows the screens.json entry NAME, 1 if it does not,
and 2 if FILE.ppm cannot be read.
"""

import gzip
import hashlib
import json
import os
import sys

# The known parts of the screen, beside this file.
SCREENS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "screens.json")
# The gzip-compressed screenshots recorded on the test Pis, beside this file.
# A screens.json template and the recordings screens_test.py reads live here.
RECORDINGS_FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "recordings")

# The bytes of one pixel in a binary PPM: red, green and blue, one byte each.
BYTES_PER_PIXEL = 3


def load_screens():
    """The known parts of the screen from screens.json, by name."""
    with open(SCREENS_FILE, encoding="utf-8") as screens_file:
        screens = json.load(screens_file)
    return {name: value for name, value in screens.items() if isinstance(value, dict)}


def recording(name):
    """The binary PPM of the recording NAME in RECORDINGS_FOLDER."""
    with gzip.open(os.path.join(RECORDINGS_FOLDER, name), "rb") as recorded:
        return recorded.read()


def picture(ppm):
    """The width, height and pixels of the binary PPM PPM."""
    _, size, _, pixels = ppm.split(b"\n", 3)
    width, height = (int(part) for part in size.split()[:2])
    return width, height, pixels


def region_rows(ppm, region):
    """The rows of pixels of the binary PPM PPM inside REGION."""
    width, _, pixels = picture(ppm)
    left, top, right, bottom = region
    return [pixels[(row * width + left) * BYTES_PER_PIXEL:(row * width + right) * BYTES_PER_PIXEL]
            for row in range(top, bottom)]


def region_sha1(ppm, region):
    """The SHA-1 of the pixels of the binary PPM PPM inside REGION (left,
    top, right, bottom, right and bottom excluded)."""
    return hashlib.sha1(b"".join(region_rows(ppm, region))).hexdigest()


def region_anywhere(ppm, template, region, sha1):
    """True if the template's REGION, with SHA-1, occurs anywhere in PPM."""
    width, height, pixels = picture(ppm)
    rows = region_rows(template, region)
    needle_row = max(range(len(rows)), key=lambda row: len(set(rows[row])))
    needle = rows[needle_row]
    left, top, right, bottom = region
    start = 0
    while True:
        found = pixels.find(needle, start)
        if found < 0:
            return False
        start = found + 1
        if found % BYTES_PER_PIXEL != 0:
            continue
        x = found // BYTES_PER_PIXEL % width
        y = found // BYTES_PER_PIXEL // width - needle_row
        if x < 0 or y < 0 or x + right - left > width or y + bottom - top > height:
            continue
        if region_sha1(ppm, [x, y, x + right - left, y + bottom - top]) == sha1:
            return True


def shows(ppm, name):
    """True if the screenshot PPM shows the screens.json entry NAME."""
    screen = load_screens()[name]
    if screen.get("anywhere"):
        return region_anywhere(ppm, recording(screen["template"]),screen["region"], screen["sha1"])
    return region_sha1(ppm, screen["region"]) == screen["sha1"]


def main(arguments):
    """Runs the command in ARGUMENTS (see the module's docstring)."""
    if len(arguments) != 3 or arguments[0] != "shows":
        print(__doc__.strip(), file=sys.stderr)
        return 2
    _, name, path = arguments
    try:
        with open(path, "rb") as image:
            ppm = image.read()
    except OSError:
        return 2
    return 0 if shows(ppm, name) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

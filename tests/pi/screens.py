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
import math
import os
import re
import sys

# The known parts of the screen, beside this file.
SCREENS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "screens.json")
# The gzip-compressed screenshots recorded on the test Pis, beside this file.
# A screens.json template and the recordings screens_test.py reads live here.
RECORDINGS_FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "recordings")

# The bytes of one pixel in a binary PPM: red, green and blue, one byte each.
BYTES_PER_PIXEL = 3
# The repository's root, two folders above this file.
REPOSITORY = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# The headers that say where the Control Board's attention panels stand in its picture.
MENU_AREA_HEADER = os.path.join(REPOSITORY, "interface", "f12", "menu_area.hpp")
MENU_LAYOUT_HEADER = os.path.join(REPOSITORY, "interface", "f12", "menu_layout.hpp")
# A whole-number constant of a C++ header: its name and its value.
CONSTANT = re.compile(r"constexpr int (k\w+) = (\d+);")
# The approved mockup's layout, which scripts/build/f12_layout.py turns into the Control Board's boxes.
LAYOUT_FILE = os.path.join(REPOSITORY, "docs", "f12-mockup", "layout.json")
# The kit's measures, which the kernel's tokens are made from (prvsly_kit_tokens.hpp), and one of them in whole pixels
# there, such as `--window-button: 15px;`: group 1 its name, group 2 its pixels.
KIT_TOKENS_FILE = os.path.join(REPOSITORY, "previously-admin", "design", "kit", "base.css")
KIT_TOKEN = re.compile(r"--([\w-]+):\s*(\d+)px;")
# What a fraction of exactly one half is rounded away from, as std::lround() rounds it.
HALF = 0.5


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


def header_constants(path):
    """The `constexpr int kName = value;` constants of the C++ header PATH, by name."""
    with open(path, encoding="utf-8") as header:
        return {name: int(value) for name, value in CONSTANT.findall(header.read())}


def attention_offset(width, height):
    """How far the Control Board's picture of WIDTH by HEIGHT moves an attention panel from where the mockup's picture
    puts it, as (right, down): AttentionOffset() in interface/f12/menu_area.hpp, its constants read from there and
    from menu_layout.hpp, so the two cannot differ but in the formula, which is the header's."""
    constants = {**header_constants(MENU_LAYOUT_HEADER), **header_constants(MENU_AREA_HEADER)}
    return ((width - constants["kPictureWidth"]) // constants["kAttentionSideParts"],
            (height - constants["kPictureHeight"]) // constants["kAttentionTopParts"])


def layout_pixel(value):
    """The pixel edge the Control Board draws the layout's coordinate VALUE, a number of at least `0`, at: the nearest whole
    number, a half rounded up, as `std::lround()` rounds it in interface/f12/menu_layout.cpp. Python's round() rounds
    a half to the even neighbor instead, so it would put some edges one pixel off."""
    return math.floor(value + HALF)


def layout_menu():
    """The Control Board's part of LAYOUT_FILE: its frame and its entries' boxes, (left, top, width, height) each."""
    with open(LAYOUT_FILE, encoding="utf-8") as layout_file:
        return json.load(layout_file)["menu"]


def menu_region():
    """The Control Board as a region (left, top, right, bottom, right and bottom excluded): its frame in LAYOUT_FILE, where
    the menu stands at every size of the picture."""
    left, top, width, height = layout_menu()["frame"]
    return (layout_pixel(left), layout_pixel(top), layout_pixel(left + width), layout_pixel(top + height))


def menu_title_region():
    """The Control Board's title bar as a region (left, top, right, bottom, right and bottom excluded): the menu's frame in
    LAYOUT_FILE from its top to the top of its first entry, so the region follows the menu's width wherever the
    mockup changes it."""
    left, top, right, _ = menu_region()
    return [left, top, right, layout_pixel(layout_menu()["entries"][0][1])]


def kit_pixels(name):
    """The kit's measure NAME, such as `window-button`, in pixels, as KIT_TOKENS_FILE sets `--NAME` on the page's root,
    from which the kernel's tokens are made. Raises KeyError where it sets none in whole pixels."""
    with open(KIT_TOKENS_FILE, encoding="utf-8") as tokens:
        return {found: int(value) for found, value in KIT_TOKEN.findall(tokens.read())}[name]


def menu_entry_middle(entry):
    """The middle of the Control Board's entry ENTRY, its row in LAYOUT_FILE, as (x, y) in the menu's picture, where the menu
    stands at every size of the picture. An entry above Cooling... stands in that row on every board."""
    left, top, width, height = layout_menu()["entries"][entry]
    return layout_pixel(left + width / 2), layout_pixel(top + height / 2)


def shows(ppm, name):
    """True if the screenshot PPM shows the screens.json entry NAME. An entry with menu_title true is the Control Board's
    title bar, its region menu_title_region(). An entry with attention true stands in the Control Board's picture where an
    attention panel stands, its region measured in the mockup's 800 by 600 picture and moved by attention_offset()
    for the screenshot's size."""
    screen = load_screens()[name]
    if screen.get("anywhere"):
        return region_anywhere(ppm, recording(screen["template"]),screen["region"], screen["sha1"])
    region = menu_title_region() if screen.get("menu_title") else screen["region"]
    if screen.get("attention"):
        width, height, _ = picture(ppm)
        right, down = attention_offset(width, height)
        region = [region[0] + right, region[1] + down, region[2] + right, region[3] + down]
    return region_sha1(ppm, region) == screen["sha1"]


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

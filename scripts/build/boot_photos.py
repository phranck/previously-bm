#!/usr/bin/env python3
"""The boot screen's photos of the NeXT as a C++ header, so the kernel
shows the device the emulator runs without reading a file as it starts.

    python3 scripts/build/boot_photos.py OUT

reads the PNG files PHOTOS names out of interface/boot/photos/ of this
tree, shrinks each until its longer side is at most PHOTO_SIDE, and writes
each into OUT as a prvsly::kit::Picture named after its file:
nextcube.png becomes kNextcubePhoto. A pixel is 0xAARRGGBB as
kit_pictures.py writes it, its opacity in the top byte and its color not
premultiplied. A PNG file is read as kit_pictures.py reads one: 8 bits a
channel, RGB or RGBA, not interlaced. A photo shrinks by the mean of the
pixels each new one covers, weighed by how much of each it covers and by
their opacity, so the color of a transparent pixel never bleeds into an
edge. OUT is written only when it would change.

Only Python's standard library is needed (docs/adr/0008).
"""

import math
import os
import sys

import kit_pictures
import kit_tokens

# The photos, by the name of their files: the cube for the NeXT Computer and
# the NeXTcube, the station for every NeXTstation (core/boot/boot_layout.hpp).
PHOTOS = ("nextcube.png", "nextstation.png")
# Where a photo is, by the name of its file.
PHOTO = "interface/boot/photos/%s"
# The longest side a photo is kept at, in pixels: 640. The boot screen draws
# the cube 512 high and the station 640 wide on a screen of 1536 rows
# (kCubeSide and kStationSide in core/boot/boot_layout.hpp), so neither grows
# there, and the kernel resizes them to the screen it has.
# docs/f12-mockup/boot.html copies it, since that page can't read this file.
PHOTO_SIDE = 640
# One channel's largest value, and where each starts in a pixel, 0xAARRGGBB.
BYTE_MAX = 0xFF
ALPHA_SHIFT = kit_pictures.ALPHA_SHIFT
RED_SHIFT = kit_pictures.RED_SHIFT
GREEN_SHIFT = kit_pictures.GREEN_SHIFT
# The header's include guard, and the header with the kit's Picture.
HEADER_GUARD = "PRVSLY_BOOT_PHOTOS_HPP_"
PICTURES_HEADER = "prvsly_kit_pictures.hpp"


def shrunk_size(width, height, side=PHOTO_SIDE):
    """The size a photo of WIDTH by HEIGHT is kept at: itself where its
    longer side is SIDE or less, else its longer side SIDE and its shorter
    one in proportion, rounded half up and never below 1."""
    longer = max(width, height)
    if longer <= side:
        return width, height

    def proportion(length):
        return max(1, int(math.floor(length * side / longer + 0.5)))

    return proportion(width), proportion(height)


def covers(source, target):
    """For each of TARGET pixels along a direction, the SOURCE pixels it
    covers as (index, share) pairs, each share the part of the source pixel
    inside it, TARGET at most SOURCE."""
    scale = source / target
    spans = []
    for index in range(target):
        start, end = index * scale, (index + 1) * scale
        spans.append([(pixel, min(end, pixel + 1) - max(start, pixel))
                      for pixel in range(int(math.floor(start)), min(source, int(math.ceil(end))))
                      if min(end, pixel + 1) > max(start, pixel)])
    return spans


def premultiplied(pixel):
    """PIXEL, 0xAARRGGBB, as [red, green, blue, opacity], each color
    channel times the opacity over 255."""
    alpha = (pixel >> ALPHA_SHIFT) & BYTE_MAX
    share = alpha / BYTE_MAX
    return [((pixel >> RED_SHIFT) & BYTE_MAX) * share, ((pixel >> GREEN_SHIFT) & BYTE_MAX) * share,
            (pixel & BYTE_MAX) * share, float(alpha)]


def straight(channels):
    """CHANNELS, [red, green, blue, opacity] premultiplied, as a pixel,
    0xAARRGGBB, its color divided by its opacity again; a pixel without
    opacity is 0."""
    red, green, blue, alpha = channels
    opacity = min(BYTE_MAX, int(math.floor(alpha + 0.5)))
    if opacity == 0:
        return 0

    def color(value):
        return min(BYTE_MAX, int(math.floor(value * BYTE_MAX / alpha + 0.5)))

    return opacity << ALPHA_SHIFT | color(red) << RED_SHIFT | color(green) << GREEN_SHIFT | color(blue)


def shrink(width, height, pixels, to_width, to_height):
    """The picture of WIDTH by HEIGHT PIXELS, each 0xAARRGGBB, row after
    row, shrunk to TO_WIDTH by TO_HEIGHT, neither above its own side, as
    the module's docstring says."""
    across, down = covers(width, to_width), covers(height, to_height)
    rows = []
    for row in range(height):
        line = [premultiplied(pixel) for pixel in pixels[row * width:(row + 1) * width]]
        rows.append([[sum(line[pixel][channel] * share for pixel, share in span) / sum(share for _, share in span)
                      for channel in range(4)] for span in across])
    shrunk = []
    for span in down:
        total = sum(share for _, share in span)
        for column in range(to_width):
            shrunk.append(straight([sum(rows[row][column][channel] * share for row, share in span) / total
                                    for channel in range(4)]))
    return shrunk


def kept(width, height, pixels):
    """The photo of WIDTH by HEIGHT PIXELS as it is kept: (its width, its
    height, its pixels), shrunk where it is larger than PHOTO_SIDE."""
    to_width, to_height = shrunk_size(width, height)
    if (to_width, to_height) == (width, height):
        return width, height, pixels
    return to_width, to_height, shrink(width, height, pixels, to_width, to_height)


def constant_of(name):
    """The constant the photo of the file NAME is written as: its file's
    name in camel case with Photo after it."""
    return kit_tokens.constant_name(os.path.splitext(name)[0] + "-photo")


def header(photos, source):
    """The header holding PHOTOS, a dict from the name of a photo's file to
    (its width, its height, its pixels), saying they came from SOURCE."""
    lines = kit_tokens.opening(HEADER_GUARD, "The boot screen's photos of the NeXT, as the kernel shows them.",
                               "Generated by scripts/build/boot_photos.py from %s. Do not edit by hand: change the "
                               "photos." % source, ["array", "cstdint"], [PICTURES_HEADER])
    for name, (width, height, pixels) in photos.items():
        constant = constant_of(name)
        lines.append("/// The pixels of `%s`, %d by %d." % (PHOTO % name, width, height))
        lines.append("inline constexpr std::array<std::uint32_t, %d> %sPixels{{" % (len(pixels), constant))
        for start in range(0, len(pixels), width):
            lines.append("    %s," % ", ".join("0x%08XU" % pixel for pixel in pixels[start:start + width]))
        lines.append("}};")
        lines.append("/// `%s` as a picture." % (PHOTO % name))
        lines.append("inline constexpr Picture %s{%d, %d, %sPixels};" % (constant, width, height, constant))
    lines += kit_tokens.closing(HEADER_GUARD)
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    photos = {}
    try:
        for name in PHOTOS:
            with open(os.path.join(root, PHOTO % name), "rb") as photo:
                photos[name] = kept(*kit_pictures.decode(photo.read()))
    except (OSError, kit_pictures.PictureError) as error:
        print("boot_photos: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(arguments[0], header(photos, "interface/boot/photos of this tree"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

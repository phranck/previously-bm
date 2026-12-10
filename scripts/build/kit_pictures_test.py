#!/usr/bin/env python3
"""Tests of kit_pictures.py: a PNG file of 8 bits a channel, RGB or RGBA
and not interlaced, is read back to its pixels whatever filter each of its
lines was written with, every other PNG file is refused, an SVG file is
drawn and any other file refused, and the header holds each picture with
its size.

    python3 scripts/build/kit_pictures_test.py
"""

import os
import struct
import unittest
import zlib

import interface_kit
import kit_pictures

# The color types a test writes: RGB and RGBA.
RGB = 2
RGBA = 6


def filtered(kind, line, previous, stride):
    """LINE written with filter KIND, PREVIOUS being the line above as it
    is, the way an encoder writes it, so that reading undoes it. A KIND
    PNG doesn't have leaves the bytes as they are."""
    written = bytearray(len(line))
    for index, value in enumerate(line):
        left = line[index - stride] if index >= stride else 0
        above = previous[index]
        upper_left = previous[index - stride] if index >= stride else 0
        predictor = {
            kit_pictures.FILTER_NONE: 0,
            kit_pictures.FILTER_SUB: left,
            kit_pictures.FILTER_UP: above,
            kit_pictures.FILTER_AVERAGE: (left + above) // 2,
            kit_pictures.FILTER_PAETH: kit_pictures.paeth(left, above, upper_left),
        }.get(kind, 0)
        written[index] = (value - predictor) & kit_pictures.BYTE_MASK
    return bytes([kind]) + bytes(written)


def png(lines, width, color_type=RGBA, depth=8, interlace=0, kinds=None):
    """A PNG file of LINES, each a line's bytes, WIDTH pixels across,
    written with the filters KINDS, one for each line, or none at all."""
    channels = kit_pictures.CHANNELS.get(color_type, 1)
    kinds = kinds or [kit_pictures.FILTER_NONE] * len(lines)
    previous = bytes(len(lines[0]))
    data = b""
    for kind, line in zip(kinds, lines):
        data += filtered(kind, line, previous, channels)
        previous = line
    compressed = zlib.compress(data)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    header = struct.pack(">IIBBBBB", width, len(lines), depth, color_type, 0, 0, interlace)
    # The data split over two chunks, as an encoder may write it.
    middle = len(compressed) // 2
    return (kit_pictures.SIGNATURE + chunk(b"IHDR", header) + chunk(b"tEXt", b"Comment\x00test")
            + chunk(b"IDAT", compressed[:middle]) + chunk(b"IDAT", compressed[middle:]) + chunk(b"IEND", b""))


class DecodeTest(unittest.TestCase):
    """What a PNG file is read back to."""

    LINES = [bytes([10, 20, 30, 255, 200, 100, 50, 128, 0, 0, 0, 0]),
             bytes([250, 5, 120, 64, 15, 240, 35, 255, 90, 90, 90, 1]),
             bytes([1, 2, 3, 4, 254, 253, 252, 251, 128, 64, 32, 16]),
             bytes([60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 170]),
             bytes([255, 0, 255, 0, 0, 255, 0, 255, 127, 128, 129, 130])]
    PIXELS = [0xFF0A141E, 0x80C86432, 0x00000000,
              0x40FA0578, 0xFF0FF023, 0x015A5A5A,
              0x04010203, 0xFBFEFDFC, 0x10804020,
              0x5A3C4650, 0x82646E78, 0xAA8C96A0,
              0x00FF00FF, 0xFF00FF00, 0x827F8081]

    def test_every_filter(self):
        """Each of the five filters, one line each, reads back to the same
        pixels, opacity in the top byte."""
        kinds = [kit_pictures.FILTER_NONE, kit_pictures.FILTER_SUB, kit_pictures.FILTER_UP,
                 kit_pictures.FILTER_AVERAGE, kit_pictures.FILTER_PAETH]
        self.assertEqual(kit_pictures.decode(png(self.LINES, 3, kinds=kinds)), (3, 5, self.PIXELS))

    def test_paeth(self):
        """The predictor picks the nearest of the three to left + above -
        upper left, left before above before upper left where two tie. The
        encoder above uses it too, so it is held to fixed values here, the
        last two being ties of left and of above with upper left."""
        for left, above, upper_left, predicted in ((1, 2, 3, 1), (5, 9, 1, 9), (10, 20, 15, 15), (0, 10, 5, 5),
                                                   (4, 1, 2, 4), (1, 4, 2, 4)):
            self.assertEqual(kit_pictures.paeth(left, above, upper_left), predicted)

    def test_rgb_is_opaque(self):
        """A file without opacity is opaque everywhere."""
        lines = [bytes([1, 2, 3, 4, 5, 6])]
        kinds = [kit_pictures.FILTER_PAETH]
        self.assertEqual(kit_pictures.decode(png(lines, 2, color_type=RGB, kinds=kinds)), (2, 1, [0xFF010203, 0xFF040506]))

    def test_refused(self):
        """Anything else is refused with a reason rather than read wrong."""
        line = [bytes(4)]
        for data in (b"GIF89a", png(line, 1, depth=16), png(line, 1, color_type=3), png(line, 1, interlace=1),
                     png(line, 1, kinds=[5]), png(line, 1)[:-20]):
            with self.assertRaises(kit_pictures.PictureError):
                kit_pictures.decode(data)


class ReadTest(unittest.TestCase):
    """Which reader a file goes to."""

    def test_by_extension(self):
        """A PNG file is decoded, an SVG file drawn, and any other refused."""
        self.assertEqual(kit_pictures.read_picture("rgb.png", png([bytes([1, 2, 3])], 1, color_type=RGB)),
                         (1, 1, [0xFF010203]))
        drawing = (b'<svg xmlns="http://www.w3.org/2000/svg" width="1" height="1" viewBox="0 0 1 1" '
                   b'shape-rendering="crispEdges"><rect x="0" y="0" width="1" height="1" fill="#010203"/></svg>')
        self.assertEqual(kit_pictures.read_picture("board.svg", drawing), (1, 1, [0xFF010203]))
        self.assertEqual(kit_pictures.read_picture("board.svg", drawing, 2), (2, 2, [0xFF010203] * 4))
        with self.assertRaises(kit_pictures.PictureError):
            kit_pictures.read_picture("icon.tiff", b"")
        with self.assertRaises(kit_pictures.PictureError):
            kit_pictures.read_picture("rgb.png", png([bytes([1, 2, 3])], 1, color_type=RGB), 2)


class AlertSignTest(unittest.TestCase):
    """The alert sign a missing disk's notification wears."""

    def test_the_kits_own_png(self):
        """The alert sign is the kit's own PNG file in this tree, which
        previously-admin/design/signs.py paints and the mockup shows, read as it is rather
        than drawn from the kit's SVG or kept as a copy here."""
        name = "previously-admin/web/parts/sign-alert.png"
        self.assertIn(("sign-alert.png", 1), kit_pictures.PICTURES)
        self.assertNotIn(("sign-alert.svg", 1), kit_pictures.PICTURES)
        with open(interface_kit.kit_file(name), "rb") as picture:
            data = picture.read()
        self.assertEqual(kit_pictures.read_picture("sign-alert.png", data), kit_pictures.decode(data))
        self.assertFalse(os.path.exists(os.path.join(interface_kit.ROOT, "docs", "f12-mockup", "sign-alert.png")))


class HeaderTest(unittest.TestCase):
    """What the header holds."""

    def test_picture(self):
        """The pixels, row by row, and the picture with its size."""
        text = kit_pictures.header({("wbtn-close.png", 1): (2, 1, [0xFF010203, 0x00000000])}, "a test")
        self.assertIn("inline constexpr std::array<std::uint32_t, 2> kWbtnClosePixels{{\n"
                      "    0xFF010203U, 0x00000000U,\n}};", text)
        self.assertIn("inline constexpr Picture kWbtnClose{2, 1, kWbtnClosePixels};", text)
        self.assertLess(text.index("struct Picture"), text.index("kWbtnClose"))

    def test_larger(self):
        """A drawing drawn larger is named for its scale, beside the one at
        its own size."""
        text = kit_pictures.header({("board-pi5.svg", 1): (1, 1, [0xFF010203]),
                                    ("board-pi5.svg", 2): (2, 2, [0xFF010203] * 4)}, "a test")
        self.assertIn("inline constexpr Picture kBoardPi5{1, 1, kBoardPi5Pixels};", text)
        self.assertIn("inline constexpr Picture kBoardPi5X2{2, 2, kBoardPi5X2Pixels};", text)


if __name__ == "__main__":
    unittest.main()

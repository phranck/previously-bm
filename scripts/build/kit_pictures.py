#!/usr/bin/env python3
"""The admin's pictures as a C++ header, so the menu draws a window's
buttons, its switches, radio buttons and Return key, its knobs'
dimple and scrollers' arrows, the icons its panels show, the boards the
Info panel shows and the signs the notifications wear, pixel for pixel as
the admin does, without a picture copied.

    python3 scripts/build/kit_pictures.py OUT

reads the PNG and SVG files PICTURES names out of
admin/web/parts/ of this tree (interface_kit.py) and
writes each into OUT as a prvsly::kit::Picture named after its file:
wbtn-close.png becomes kWbtnClose and board-pi5.svg kBoardPi5, and a
drawing also drawn larger, several pixels to each of its own, carries that
number: board-pi5.svg at 2 becomes kBoardPi5X2. A pixel is
0xAARRGGBB, its opacity in the top byte, which is 0xFF throughout a file
without opacity. Only the kind of PNG file the admin's parts are is read:
8 bits a channel, RGB or RGBA, not interlaced. An SVG file is drawn as
WebKit draws it at that size (svg_pictures.py). OUT is written only when
it would change.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import struct
import sys
import zlib

import interface_kit
import kit_tokens
import svg_pictures

# The boards and the wordmark as the boot screen shows them: the board at
# 144 by 96, a little smaller than the boot picture Linux shows, and the
# wordmark at 3 pixels to its dot (P111, phranck on November 1, 2026).
BOOT_BOARD_SCALE = 2
BOOT_WORDMARK_SCALE = 3
# The pictures, each as the name of its file and how many pixels each of its
# own is drawn, 1 being its own size. The notifications' signs are among them:
# the stop sign, the information sign, and the alert sign as the PNG file the
# kit's design/signs.py paints from the shapes of its sign-alert.svg, which
# the F12 mockup (docs/f12-mockup/notify.html) shows as well.
PICTURES = (("wbtn-close.png", 1), ("wbtn-mini.png", 1), ("switch.png", 1), ("switch-on.png", 1), ("radio.png", 1),
            ("radio-on.png", 1), ("return-key.png", 1), ("dimple.png", 1), ("arrow-up.png", 1), ("arrow-down.png", 1),
            ("arrow-left.png", 1), ("arrow-right.png", 1), ("branch.png", 1), ("branch-chosen.png", 1),
            ("Workspace.png", 1), ("winchester.png", 1), ("nextcube.png", 1), ("nextstation.png", 1),
            ("Previously.png", 1), ("board-pi4.svg", 1), ("board-pi5.svg", 1), ("board-cm4.svg", 1),
            ("board-cm5.svg", 1), ("board-pi4.svg", BOOT_BOARD_SCALE), ("board-pi5.svg", BOOT_BOARD_SCALE),
            ("board-cm4.svg", BOOT_BOARD_SCALE), ("board-cm5.svg", BOOT_BOARD_SCALE),
            ("wordmark.svg", BOOT_WORDMARK_SCALE), ("stop.png", 1), ("sign-info.svg", 1),
            ("sign-alert.png", 1))
# Where a picture is, by the name of its file.
PICTURE = "admin/web/parts/%s"
# The bytes every PNG file begins with.
SIGNATURE = b"\x89PNG\r\n\x1a\n"
# A chunk's length and type, ahead of its body, and the checksum after it.
CHUNK_HEAD = struct.Struct(">I4s")
CHUNK_CHECKSUM = 4
# The chunks read: the picture's header, its compressed lines, its end.
HEADER_CHUNK = b"IHDR"
DATA_CHUNK = b"IDAT"
# The header: width, height, bits a channel, color type, compression,
# filtering and interlacing.
HEADER = struct.Struct(">IIBBBBB")
# The bits a channel that are read.
CHANNEL_BITS = 8
# The channels of each color type that is read: RGB and RGBA.
CHANNELS = {2: 3, 6: 4}
# The interlacing that is read: none.
NOT_INTERLACED = 0
# A line's filters, by the number ahead of its bytes.
FILTER_NONE, FILTER_SUB, FILTER_UP, FILTER_AVERAGE, FILTER_PAETH = range(5)
# One byte's values.
BYTE_MASK = 0xFF
# A pixel's opacity where the file has none.
OPAQUE = 0xFF
# Where each channel starts in a pixel of the header, 0xAARRGGBB.
GREEN_SHIFT = CHANNEL_BITS
RED_SHIFT = GREEN_SHIFT + CHANNEL_BITS
ALPHA_SHIFT = RED_SHIFT + CHANNEL_BITS
# The header's include guard.
HEADER_GUARD = "PRVSLY_KIT_PICTURES_HPP_"


class PictureError(Exception):
    """A file that isn't a picture this reads, with a message for people."""


def chunks(data):
    """DATA's chunks, each as (its type, its body). Raises PictureError where
    DATA is no PNG file or a chunk runs past its end."""
    if not data.startswith(SIGNATURE):
        raise PictureError("a file that isn't PNG")
    position = len(SIGNATURE)
    while position < len(data):
        if position + CHUNK_HEAD.size > len(data):
            raise PictureError("a chunk cut off in its head")
        size, kind = CHUNK_HEAD.unpack_from(data, position)
        start = position + CHUNK_HEAD.size
        end = start + size
        if end + CHUNK_CHECKSUM > len(data):
            raise PictureError("a chunk running past the file's end")
        yield kind, data[start:end]
        position = end + CHUNK_CHECKSUM


def paeth(left, above, upper_left):
    """The Paeth predictor of the PNG specification: whichever of LEFT,
    ABOVE and UPPER_LEFT is nearest to LEFT + ABOVE - UPPER_LEFT, in that
    order where two are as near."""
    estimate = left + above - upper_left
    to_left, to_above, to_upper_left = abs(estimate - left), abs(estimate - above), abs(estimate - upper_left)
    if to_left <= to_above and to_left <= to_upper_left:
        return left
    if to_above <= to_upper_left:
        return above
    return upper_left


def unfiltered(kind, line, previous, stride):
    """LINE's bytes as they were before filter KIND, with PREVIOUS the line
    above as read back, zeros above the first, and STRIDE the bytes of one
    pixel. Raises PictureError for a KIND PNG doesn't have."""
    result = bytearray(line)
    for index, value in enumerate(result):
        left = result[index - stride] if index >= stride else 0
        above = previous[index]
        upper_left = previous[index - stride] if index >= stride else 0
        if kind == FILTER_NONE:
            predictor = 0
        elif kind == FILTER_SUB:
            predictor = left
        elif kind == FILTER_UP:
            predictor = above
        elif kind == FILTER_AVERAGE:
            predictor = (left + above) // 2
        elif kind == FILTER_PAETH:
            predictor = paeth(left, above, upper_left)
        else:
            raise PictureError("a line with filter %d, which PNG doesn't have" % kind)
        result[index] = (value + predictor) & BYTE_MASK
    return result


def decode(data):
    """The picture the PNG file DATA holds, as (its width, its height, its
    pixels row after row, each 0xAARRGGBB). Raises PictureError for any
    file that isn't 8 bits a channel, RGB or RGBA and not interlaced, or
    whose lines don't fill it."""
    header, compressed = None, b""
    for kind, body in chunks(data):
        if kind == HEADER_CHUNK:
            header = HEADER.unpack(body)
        elif kind == DATA_CHUNK:
            compressed += body
    if header is None:
        raise PictureError("a PNG file without a header")
    width, height, bits, color_type, _, _, interlacing = header
    if bits != CHANNEL_BITS or color_type not in CHANNELS or interlacing != NOT_INTERLACED:
        raise PictureError("a PNG file of %d bits a channel, color type %d and interlacing %d; only %d bits of RGB "
                           "or RGBA without interlacing are read" % (bits, color_type, interlacing, CHANNEL_BITS))
    channels = CHANNELS[color_type]
    stride = width * channels
    try:
        lines = zlib.decompress(compressed)
    except zlib.error as error:
        raise PictureError("lines that don't decompress: %s" % error) from error
    if len(lines) != height * (1 + stride):
        raise PictureError("%d bytes of lines for %d by %d pixels" % (len(lines), width, height))
    pixels, previous = [], bytes(stride)
    for row in range(height):
        start = row * (1 + stride)
        line = unfiltered(lines[start], lines[start + 1:start + 1 + stride], previous, channels)
        for column in range(width):
            red, green, blue, *alpha = line[column * channels:(column + 1) * channels]
            opacity = alpha[0] if alpha else OPAQUE
            pixels.append(opacity << ALPHA_SHIFT | red << RED_SHIFT | green << GREEN_SHIFT | blue)
        previous = line
    return width, height, pixels


def read_picture(name, data, scale=1):
    """The picture the file NAME holds, its bytes DATA, as (its width, its
    height, its pixels row after row, each 0xAARRGGBB): a PNG file decoded,
    an SVG file drawn SCALE pixels to each of its own (svg_pictures.py), 1
    unless it is given. Raises PictureError for a file of another kind, one
    that isn't a picture this reads, and a PNG file asked for larger, and
    svg_pictures.DrawingError for a drawing written otherwise than it
    reads."""
    extension = os.path.splitext(name)[1]
    if extension == ".svg":
        return svg_pictures.rasterize(data, scale)
    if extension != ".png":
        raise PictureError("%s, where only PNG and SVG files are read" % name)
    if scale != 1:
        raise PictureError("%s at %r, where a PNG file is read only at its own size" % (name, scale))
    return decode(data)


def constant_of(name, scale):
    """The constant the picture of the file NAME, drawn SCALE pixels to each
    of its own, is written as: its file's name in camel case, with X and
    SCALE after it where SCALE isn't 1."""
    stem = os.path.splitext(name)[0]
    return kit_tokens.constant_name(stem if scale == 1 else "%s-x%d" % (stem, scale))


def header(pictures, source):
    """The header holding PICTURES, a dict from (the name of a picture's
    file, how many pixels each of its own is drawn) to (its width, its
    height, its pixels), saying they came from SOURCE."""
    lines = kit_tokens.opening(HEADER_GUARD, "The admin's pictures the menu draws, pixel for pixel.",
                               kit_tokens.generated("scripts/build/kit_pictures.py", source), ["array", "cstdint", "span"])
    lines += ["/// Where a picture's pixel holds its opacity: bit `%d`, above its" % ALPHA_SHIFT,
             "/// `0xRRGGBB`.",
             "inline constexpr unsigned kPictureAlphaShift = %d;" % ALPHA_SHIFT,
             "",
             "/// One of the admin's pictures, rows from the top. Each pixel is",
             "/// `0xAARRGGBB`: its color as the kit writes colors, and above it its",
             "/// opacity, `0xFF` covering what is under it, `0x00` leaving it, and every",
             "/// value between mixing the two in that share, as a browser lays a",
             "/// background image.",
             "struct Picture {",
             "  /// Its columns, from `1` up as the generator writes it; `0`, nothing,",
             "  /// by default, which draws nothing.",
             "  int width = 0;",
             "  /// Its rows, likewise; `0` by default.",
             "  int height = 0;",
             "  /// Its pixels, `width` times `height` of them; none by default.",
             "  std::span<const std::uint32_t> pixels{};",
             "};",
             ""]
    for (name, scale), (width, height, pixels) in pictures.items():
        constant = constant_of(name, scale)
        drawn = "" if scale == 1 else " drawn %d pixels to each of its own" % scale
        lines.append("/// The pixels of `%s`%s, %d by %d." % (PICTURE % name, drawn, width, height))
        lines.append("inline constexpr std::array<std::uint32_t, %d> %sPixels{{" % (len(pixels), constant))
        # One of the picture's rows a line, so the header reads as the picture.
        for start in range(0, len(pixels), width):
            lines.append("    %s," % ", ".join("0x%08XU" % pixel for pixel in pixels[start:start + width]))
        lines.append("}};")
        lines.append("/// `%s`%s as a picture." % (PICTURE % name, drawn))
        lines.append("inline constexpr Picture %s{%d, %d, %sPixels};" % (constant, width, height, constant))
    lines += kit_tokens.closing(HEADER_GUARD)
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        pictures = {}
        for name, scale in PICTURES:
            with open(interface_kit.kit_file(PICTURE % name), "rb") as picture:
                pictures[(name, scale)] = read_picture(name, picture.read(), scale)
    except (interface_kit.KitError, PictureError, svg_pictures.DrawingError) as error:
        print("kit_pictures: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(arguments[0], header(pictures, "admin/web/parts of this tree"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

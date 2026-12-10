#!/usr/bin/env python3
"""The admin's edges as a C++ header, so the menu draws a surface's edge
pixel for pixel as the admin does, without a pattern copied.

    python3 scripts/build/kit_edges.py OUT

reads every edge-NAME.svg out of previously-admin/web/parts/ of this tree
(interface_kit.py), which holds edge-sunken.svg, edge-raised.svg,
edge-groove.svg and edge-slot.svg. previously-admin/design/edges.py draws each from a pattern of five by
five pixels, two lines on every side round a middle row and column, and
widens that middle for the browser to stretch. This takes the pattern back
out of the drawing: its first two rows and columns, the first of the
middle, and its last two. Each pixel becomes its color, 0xRRGGBB, or
prvsly::kit::kEdgeClear where nothing is drawn and the surface shows. OUT
is written only when it would change.

Only Python's standard library is needed (docs/adr/0008).
"""

import re
import sys

import interface_kit
import kit_tokens

# The folder previously-admin/design/edges.py draws the edges' pictures into.
PARTS = "previously-admin/web/parts"
# Where an edge's picture is, by its name.
PICTURE = PARTS + "/edge-%s.svg"
# An edge's picture among the parts, the edge's name its group.
EDGE_PICTURE = re.compile(r"^" + re.escape(PARTS) + r"/edge-([a-z]+)\.svg$")
# The pixels of a pattern's side: two lines, the middle, two lines.
PATTERN_SIZE = 5
# The lines on each side of a pattern.
LINES = 2
# The picture's size in pixels, which it draws square.
WIDTH = re.compile(r'<svg[^>]*\swidth="([0-9]+)"')
# One gray's pixels.
PATH = re.compile(r'<path fill="#([0-9a-fA-F]{6})" d="([^"]*)"')
# One pixel of a path.
PIXEL = re.compile(r"M([0-9]+) ([0-9]+)h1v1h-1z")
# What stands for a pixel nothing is drawn on, in the header.
CLEAR = "kEdgeClear"
# The header's include guard.
HEADER_GUARD = "PRVSLY_KIT_EDGES_HPP_"


class EdgeError(Exception):
    """A picture that holds no edge pattern, with a message for people."""


def edge_names(files):
    """The edges among FILES, paths from the root of the tree as
    interface_kit.kit_files() gives them: the name of each picture
    previously-admin/design/edges.py draws, in the order FILES has them. So the edges are
    the ones the drawer holds, and no list here has to follow it."""
    return [match.group(1) for match in map(EDGE_PICTURE.match, files) if match]


def grid(svg):
    """The pixels SVG draws, row after row: each its color as six hex
    digits, or None where nothing is drawn."""
    width = WIDTH.search(svg)
    if not width:
        raise EdgeError("a picture without a width")
    size = int(width.group(1))
    cells = [[None] * size for _ in range(size)]
    for color, path in PATH.findall(svg):
        for column, row in PIXEL.findall(path):
            cells[int(row)][int(column)] = color.upper()
    return cells


def pattern(cells):
    """The five by five pattern the widened CELLS were drawn from. Raises
    EdgeError where CELLS are too small or their middle is not one row and
    one column repeated, which is all a widened pattern can be."""
    size = len(cells)
    if size < PATTERN_SIZE:
        raise EdgeError("a picture of %d pixels holds no pattern of %d" % (size, PATTERN_SIZE))
    middle = range(LINES, size - LINES)
    if any(cells[row] != cells[LINES] for row in middle) or \
            any(line[column] != line[LINES] for line in cells for column in middle):
        raise EdgeError("a picture whose middle isn't one row and one column repeated")
    kept = [0, 1, LINES, size - 2, size - 1]
    return [[cells[row][column] for column in kept] for row in kept]


def header(patterns, source):
    """The header holding PATTERNS, a dict from an edge's name to its
    pattern, saying they came from SOURCE."""
    lines = kit_tokens.opening(HEADER_GUARD, "The admin's edges, as patterns of five by five pixels.",
                               kit_tokens.generated("scripts/build/kit_edges.py", source), ["array", "cstddef", "cstdint"])
    lines += ["/// The pixels of an edge pattern's side: `%d`, two lines, the middle and" % PATTERN_SIZE,
             "/// two lines.",
             "inline constexpr std::size_t kEdgePatternSize = %d;" % PATTERN_SIZE,
             "/// A pixel of a pattern nothing is drawn on, where the surface shows:",
             "/// `0xFF000000`, which no `0xRRGGBB` color is.",
             "inline constexpr std::uint32_t %s = 0xFF000000U;" % CLEAR,
             "/// An edge pattern, rows from the top, each pixel `0xRRGGBB` or `%s`." % CLEAR,
             "using EdgePattern = std::array<std::array<std::uint32_t, kEdgePatternSize>, kEdgePatternSize>;",
             ""]
    for name, rows in patterns.items():
        lines.append("/// The %s edge, from `%s`." % (name, PICTURE % name))
        lines.append("inline constexpr EdgePattern %s{{" % kit_tokens.constant_name("edge-" + name))
        for row in rows:
            pixels = ", ".join(CLEAR if pixel is None else "0x%sU" % pixel for pixel in row)
            lines.append("    {%s}," % pixels)
        lines.append("}};")
    lines += kit_tokens.closing(HEADER_GUARD)
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        patterns = {}
        for name in edge_names(interface_kit.kit_files(PARTS)):
            with open(interface_kit.kit_file(PICTURE % name), encoding="utf-8") as picture:
                patterns[name] = pattern(grid(picture.read()))
    except (interface_kit.KitError, EdgeError) as error:
        print("kit_edges: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(arguments[0], header(patterns, "previously-admin/web/parts of this tree"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

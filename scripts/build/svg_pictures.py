#!/usr/bin/env python3
"""The kit's drawings as pixels, so the menu shows a drawing the admin shows
from an SVG file as WebKit draws it, without a picture of it kept anywhere.
kit_pictures.py reads each SVG file it names through this.

    width, height, pixels = svg_pictures.rasterize(data)
    width, height, pixels = svg_pictures.rasterize(data, scale)

draws the drawing at its own size, or SCALE pixels to each of its own, a
whole number from 1 up, as WebKit draws it at that size. It reads the part
of SVG the kit's drawings are written in, which previously-admin/design/boards.py,
previously-admin/design/wordmark.py and previously-admin/design/signs.py write:

- an svg element whose viewBox is 0 0 WIDTH HEIGHT, as wide and as tall as
  its width and height say in whole pixels, and which names its
  shape-rendering;
- g elements with a fill, a transform of translate() and scale(), a
  shape-rendering, and an id, which names the group and changes nothing;
- rect elements with x, y, width, height and a fill;
- path elements of M, L, H, V, C and Z in absolute coordinates, with a
  transform of their own as a group's, filled, or stroked 1 pixel wide
  where edges are crisp and no group scales them: in lines across and down
  through pixels' middles, or, drawn at its own size, closed with slanted
  lines among them.

Shapes are painted in the file's order, each over what is under it. Under
shape-rendering crispEdges a pixel takes a shape's color where the pixel's
middle lies inside it or on its edge, as WebKit paints the middles a
slanted edge runs through; under geometricPrecision the color mixes into
the pixel by the share of the pixel the shape covers, and the shape has to
lie inside the drawing. A fill paints the inside of a path's lines by the
nonzero rule. A stroke of lines across and down paints the pixels its lines
run through, and a line's end on a pixel's edge counts to the pixel right
of the edge or above it, which is where WebKit paints one pixel more than
the stroke's outline holds. Drawn larger, no edge of a stroke's outline
falls on a pixel's middle any more, and it paints the pixels its outline
holds: one unit wide, ending where its line ends and joined square at its
corners. A closed stroke with slanted lines paints the pixels its outline
holds, a pixel wide and mitered at its corners, as SVG joins a stroke
where a drawing names no stroke-linejoin. Anything else is refused with
DrawingError, so a drawing never reaches the menu drawn otherwise than the
admin shows it.

A pixel comes out as 0xAARRGGBB, its opacity in the top byte and
0x00000000 where nothing is painted, as kit_pictures.py writes a PNG
file's.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import math
import re
import xml.etree.ElementTree as ElementTree

# The namespace every element of a drawing is in.
SVG_NAMESPACE = "{http://www.w3.org/2000/svg}"
# The attributes each element that is read may have.
ATTRIBUTES = {
    "svg": {"width", "height", "viewBox", "shape-rendering"},
    "g": {"fill", "transform", "shape-rendering", "id"},
    "rect": {"x", "y", "width", "height", "fill"},
    "path": {"d", "fill", "stroke", "transform"},
}
# The svg element's whole-pixel width and height.
WHOLE_PIXELS = re.compile(r"[0-9]+\Z")
# shape-rendering's values that are read, by whether each smooths a
# shape's edges.
SMOOTHING = {"crispEdges": False, "geometricPrecision": True}
# The fill or stroke that paints nothing.
NO_PAINT = "none"
# The fill where no element names one: black, SVG's.
DEFAULT_FILL = "#000000"
# A color: #RGB or #RRGGBB.
COLOR = re.compile(r"#([0-9a-fA-F]{3}|[0-9a-fA-F]{6})\Z")
# The digits of a #RGB color, each standing for itself twice.
SHORT_COLOR_DIGITS = 3
# The digits of each channel in a #RRGGBB color.
CHANNEL_DIGITS = 2
# A number, as an attribute or a path writes it.
NUMBER = r"[-+]?(?:[0-9]+\.?[0-9]*|\.[0-9]+)(?:[eE][-+]?[0-9]+)?"
NUMBERS = re.compile(NUMBER)
# A transform's steps: translate(X [Y]) and scale(X [Y]).
TRANSFORM_STEP = re.compile(r"\s*(translate|scale)\(([^)]*)\)\s*")
# A path's tokens: a command, a number, what separates them, and anything
# else, which is refused.
PATH_TOKEN = re.compile(r"([MLHVCZ])|(%s)|([,\s]+)|(.)" % NUMBER)
# The numbers each path command takes.
COMMAND_NUMBERS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "Z": 0}
# The commands told apart: a move, a line, which is also what a move's
# further pairs of numbers draw as SVG reads them, a curve, and a close.
MOVE, LINE, CURVE, CLOSE = "M", "L", "C", "Z"
# Half a pixel: how far a pixel's middle lies from its edges, and the half
# that rounds a share to the nearest byte.
HALF_PIXEL = 0.5
# The longest straight line a curve is drawn with, in pixels.
CURVE_STEP = 0.1
# The lines across each row a smoothed shape's share of a pixel is taken
# along; each holds 1/256 of the pixel, below what a byte tells apart.
SMOOTH_SUBROWS = 256
# A transform that moves nothing: (scale across, scale down, move across,
# move down).
IDENTITY = (1.0, 1.0, 0.0, 0.0)
# How far a corner's miter may reach, as a share of half the stroke's width,
# before SVG cuts it off: 4, stroke-miterlimit's value where a drawing names
# none. A sharper corner is refused rather than cut.
MITER_LIMIT = 4.0
# One byte's largest value, a channel's or an opacity's.
BYTE_MAX = 255
# Where each channel starts in 0xAARRGGBB.
GREEN_SHIFT = 8
RED_SHIFT = 16
ALPHA_SHIFT = 24

# What an element passes on to those inside it: its fill, whether it
# smooths edges, and its transform.
Style = collections.namedtuple("Style", "fill smooth transform")


class DrawingError(Exception):
    """A drawing that isn't written in the SVG this reads, with a message
    for people."""


def color_of(text):
    """The color TEXT names, #RGB or #RRGGBB, as (red, green, blue), each
    0 to 255. Raises DrawingError for anything else."""
    match = COLOR.match(text)
    if not match:
        raise DrawingError("a color %r, where only #RGB and #RRGGBB are read" % text)
    digits = match.group(1)
    if len(digits) == SHORT_COLOR_DIGITS:
        digits = "".join(digit * CHANNEL_DIGITS for digit in digits)
    return tuple(int(digits[start:start + CHANNEL_DIGITS], 16) for start in range(0, len(digits), CHANNEL_DIGITS))


def numbers_of(text):
    """The numbers in TEXT, as floats."""
    return [float(number) for number in NUMBERS.findall(text)]


def compose(outer, inner):
    """The transform that does INNER and then OUTER, each as IDENTITY
    writes one."""
    outer_across, outer_down, outer_move_across, outer_move_down = outer
    inner_across, inner_down, inner_move_across, inner_move_down = inner
    return (outer_across * inner_across, outer_down * inner_down, outer_across * inner_move_across + outer_move_across,
            outer_down * inner_move_down + outer_move_down)


def transform_of(text):
    """The transform TEXT writes, its steps applied from the last to the
    first as SVG's are. Raises DrawingError for a step other than
    translate() and scale() or one with the wrong count of numbers."""
    transform, position = IDENTITY, 0
    for match in TRANSFORM_STEP.finditer(text):
        if match.start() != position:
            break
        position = match.end()
        step, numbers = match.group(1), numbers_of(match.group(2))
        if not 1 <= len(numbers) <= 2:
            raise DrawingError("a transform %r, whose %s takes one or two numbers" % (text, step))
        if step == "translate":
            transform = compose(transform, (1.0, 1.0, numbers[0], numbers[1] if len(numbers) == 2 else 0.0))
        else:
            transform = compose(transform, (numbers[0], numbers[-1], 0.0, 0.0))
    if text[position:].strip():
        raise DrawingError("a transform %r, where only translate() and scale() are read" % text)
    return transform


def place(transform, point):
    """POINT through TRANSFORM, in the drawing's pixels."""
    scale_across, scale_down, move_across, move_down = transform
    return (point[0] * scale_across + move_across, point[1] * scale_down + move_down)


def commands_of(data):
    """The path DATA's commands, each as (its letter, its numbers), a
    command repeated for each further set of its numbers, and a move's
    further pairs as lines. Raises DrawingError for a relative command, a
    command this doesn't read, or numbers that don't fit their command."""
    tokens = []
    for match in PATH_TOKEN.finditer(data):
        command, number, _, other = match.groups()
        if other is not None:
            raise DrawingError("a path with %r, where only M, L, H, V, C and Z in absolute coordinates are read" % other)
        if command:
            tokens.append(command)
        elif number:
            tokens.append(float(number))
    commands, index, letter = [], 0, None
    while index < len(tokens):
        if isinstance(tokens[index], str):
            letter = tokens[index]
            index += 1
        elif letter in (None, CLOSE):
            raise DrawingError("a path with numbers no command takes")
        count = COMMAND_NUMBERS[letter]
        numbers = tokens[index:index + count]
        if len(numbers) != count or any(isinstance(number, str) for number in numbers):
            raise DrawingError("a path whose %s doesn't have its %d numbers" % (letter, count))
        commands.append((letter, numbers))
        index += count
        if letter == MOVE:
            letter = LINE
    return commands


def curve(start, first_control, second_control, end):
    """The points after START along the cubic curve from START to END that
    FIRST_CONTROL and SECOND_CONTROL bend, all in pixels, no two of them
    farther apart than CURVE_STEP along its control lines."""
    controls = (start, first_control, second_control, end)
    reach = sum(math.dist(earlier, later) for earlier, later in zip(controls, controls[1:]))
    steps = max(1, math.ceil(reach / CURVE_STEP))
    points = []
    for step in range(1, steps + 1):
        share = step / steps
        rest = 1.0 - share
        # The cubic Bernstein weights of the four controls.
        weights = (rest ** 3, 3 * rest * rest * share, 3 * rest * share * share, share ** 3)
        points.append(tuple(sum(weight * control[axis] for weight, control in zip(weights, controls)) for axis in (0, 1)))
    return points


def subpaths_of(data, transform):
    """The path DATA's subpaths through TRANSFORM, each as (its points in
    the drawing's pixels, whether Z closed it), a curve as short lines.
    Raises DrawingError where the path draws before it moves."""
    subpaths, points, current, start = [], None, None, None
    for letter, numbers in commands_of(data):
        if letter == MOVE:
            if points and len(points) > 1:
                subpaths.append((points, False))
            current = start = (numbers[0], numbers[1])
            points = [place(transform, current)]
            continue
        if points is None:
            raise DrawingError("a path that draws before it moves")
        if letter == CURVE:
            controls = [place(transform, (numbers[index], numbers[index + 1])) for index in (0, 2, 4)]
            points.extend(curve(points[-1], *controls))
            current = (numbers[4], numbers[5])
        elif letter == CLOSE:
            subpaths.append((points, True))
            current = start
            points = [place(transform, start)]
        else:
            current = {"L": (numbers[0], numbers[-1]), "H": (numbers[0], current[1]), "V": (current[0], numbers[0])}[letter]
            points.append(place(transform, current))
    if points and len(points) > 1:
        subpaths.append((points, False))
    return subpaths


def heading(start, end):
    """Which way the line from START to END runs, as (across, down), each
    -1, 0 or 1."""
    return tuple((later > earlier) - (later < earlier) for earlier, later in zip(start, end))


def through_middles(position):
    """Whether POSITION, across or down, runs through pixels' middles."""
    return position - math.floor(position) == HALF_PIXEL


def slanted(subpaths):
    """Whether any line of SUBPATHS runs neither across nor down."""
    return any(all(heading(start, end)) for points, _ in subpaths for start, end in zip(points, points[1:]))


def square_to(start, end):
    """The unit vector square to the line from START to END, a quarter turn
    from where it heads."""
    across, down = end[0] - start[0], end[1] - start[1]
    length = math.hypot(across, down)
    return (-down / length, across / length)


def mitered(corners, offset):
    """The corners of the closed line through CORNERS moved OFFSET pixels to
    one side, each where its two lines meet once moved, which is where a
    mitered stroke's outline turns. Raises DrawingError for a line turning
    straight back and a corner whose miter reaches past MITER_LIMIT."""
    moved = []
    for index, corner in enumerate(corners):
        before = square_to(corners[index - 1], corner)
        after = square_to(corner, corners[(index + 1) % len(corners)])
        middle = (before[0] + after[0], before[1] + after[1])
        # Half the middle's length is the cosine of half the turn, which the
        # miter's reach divides the offset by.
        half_turn_cosine = math.hypot(*middle) / 2
        if half_turn_cosine == 0 or 1 / half_turn_cosine > MITER_LIMIT:
            raise DrawingError("a stroke turning too sharply at %r to be mitered" % (corner,))
        reach = offset / half_turn_cosine / (2 * half_turn_cosine)
        moved.append((corner[0] + middle[0] * reach, corner[1] + middle[1] * reach))
    return moved


def mitered_outlines(subpaths):
    """The outline of a crisp 1 pixel stroke along the closed SUBPATHS,
    mitered at its corners: for each, its corners moved half a pixel to
    either side, the inner ones wound against the outer, so the ring between
    them fills by the nonzero rule. Raises DrawingError for a subpath Z
    doesn't close, and as mitered() does."""
    outlines = []
    for points, closed in subpaths:
        if not closed:
            raise DrawingError("a slanted stroke Z doesn't close, where only closed ones are read")
        corners = [point for index, point in enumerate(points) if index == 0 or point != points[index - 1]]
        if len(corners) > 1 and corners[-1] == corners[0]:
            corners.pop()
        outlines.append(mitered(corners, HALF_PIXEL))
        outlines.append(list(reversed(mitered(corners, -HALF_PIXEL))))
    return outlines


def stroke_lines(subpaths):
    """The lines of a crisp 1 pixel stroke along SUBPATHS, in the drawing's
    own pixels, each as (its start, its end, whether another line joins it
    at its start, whether one joins it at its end). Raises DrawingError for a
    line neither across nor down, one not through pixels' middles, and one
    turning straight back."""
    for points, closed in subpaths:
        corners = [point for index, point in enumerate(points) if index == 0 or point != points[index - 1]]
        if closed and len(corners) > 1 and corners[-1] == corners[0]:
            corners.pop()
        lines = list(zip(corners, corners[1:] + corners[:1] if closed else corners[1:]))
        for index, (start, end) in enumerate(lines):
            across, down = heading(start, end)
            if across and down:
                raise DrawingError("a stroke from %r to %r, where only lines across and down are read" % (start, end))
            if not through_middles(start[1] if across else start[0]):
                raise DrawingError("a stroke from %r to %r, where only lines through pixels' middles are read" % (start, end))
            following = lines[(index + 1) % len(lines)] if closed or index + 1 < len(lines) else None
            if following and heading(*following) == (-across, -down):
                raise DrawingError("a stroke turning straight back at %r" % (end,))
            yield start, end, closed or index > 0, following is not None


def stroke_cover(subpaths, width, height):
    """The pixels of a WIDTH by HEIGHT drawing a crisp 1 pixel stroke along
    SUBPATHS paints at the drawing's own size, each as (its place, row after
    row, 1.0): those its lines run through, a line's end on a pixel's edge
    counting to the pixel right of the edge or above it, as WebKit paints
    such a stroke. Raises DrawingError as stroke_lines() does."""
    painted = set()
    for start, end, _, _ in stroke_lines(subpaths):
        if heading(start, end)[0]:
            row = math.floor(start[1])
            low, high = sorted((start[0], end[0]))
            painted.update((column, row) for column in range(math.floor(low), math.floor(high) + 1))
        else:
            column = math.floor(start[0])
            low, high = sorted((start[1], end[1]))
            painted.update((column, row) for row in range(math.ceil(low) - 1, math.ceil(high)))
    return [(row * width + column, 1.0) for column, row in sorted(painted) if 0 <= column < width and 0 <= row < height]


def stroke_outlines(subpaths, scale):
    """The outline of a crisp 1 pixel stroke along SUBPATHS, in the
    drawing's own pixels, drawn SCALE pixels to each of them: a rectangle a
    pixel wide round each line, which reaches half a pixel past an end
    another line joins, so its corners are joined square. Each rectangle is
    wound the same way, so together they fill by the nonzero rule. Raises
    DrawingError as stroke_lines() does."""
    half = HALF_PIXEL
    outlines = []
    for start, end, joined_at_start, joined_at_end in stroke_lines(subpaths):
        across, down = heading(start, end)
        first = (start[0] - across * half * joined_at_start, start[1] - down * half * joined_at_start)
        last = (end[0] + across * half * joined_at_end, end[1] + down * half * joined_at_end)
        left, right = sorted((first[0], last[0])) if across else (start[0] - half, start[0] + half)
        top, bottom = sorted((first[1], last[1])) if down else (start[1] - half, start[1] + half)
        outlines.append([(left * scale, top * scale), (right * scale, top * scale), (right * scale, bottom * scale),
                         (left * scale, bottom * scale)])
    return outlines


def edges_of(outlines):
    """The edges of OUTLINES, each a list of points closed back to its
    first, as (from, to) pairs."""
    for points in outlines:
        for index, start in enumerate(points):
            yield start, points[(index + 1) % len(points)]


def edges_by_row(outlines, height):
    """The rows of a drawing HEIGHT pixels tall that OUTLINES reach, each
    with the edges of OUTLINES that reach it and aren't level, as (the row,
    its edges) pairs from the top."""
    rows = {}
    for start, end in edges_of(outlines):
        if start[1] == end[1]:
            continue
        top, bottom = sorted((start[1], end[1]))
        for row in range(max(0, math.floor(top)), min(height, math.ceil(bottom))):
            rows.setdefault(row, []).append((start, end))
    return sorted(rows.items())


def spans(edges, down):
    """Where the line across at DOWN lies inside the outlines EDGES belong
    to by the nonzero rule, as (where it enters, where it leaves) pairs from
    the left."""
    crossings = sorted((start[0] + (down - start[1]) * (end[0] - start[0]) / (end[1] - start[1]),
                        1 if end[1] > start[1] else -1)
                       for start, end in edges if min(start[1], end[1]) <= down < max(start[1], end[1]))
    inside, winding, entered = [], 0, 0.0
    for across, step in crossings:
        if not winding:
            entered = across
        winding += step
        if not winding:
            inside.append((entered, across))
    return inside


def crisp_cover(outlines, width, height):
    """The pixels of a WIDTH by HEIGHT drawing whose middles lie inside
    OUTLINES by the nonzero rule, or on an edge across them, each as (its
    place, row after row, 1.0)."""
    covered = []
    for row, edges in edges_by_row(outlines, height):
        for entered, leaving in spans(edges, row + HALF_PIXEL):
            # The columns whose middles lie from where the span enters to
            # where it leaves, both ends included.
            for column in range(max(0, math.ceil(entered - HALF_PIXEL)), min(width, math.floor(leaving - HALF_PIXEL) + 1)):
                covered.append((row * width + column, 1.0))
    return covered


def smooth_cover(outlines, width, height):
    """The share of each pixel of a WIDTH by HEIGHT drawing that OUTLINES
    cover by the nonzero rule, as (its place, row after row, the share) for
    every pixel they reach: exact across, and taken along SMOOTH_SUBROWS
    lines across each row. Raises DrawingError where they reach outside the
    drawing."""
    for across, down in (point for edge in edges_of(outlines) for point in edge):
        if not (0 <= across <= width and 0 <= down <= height):
            raise DrawingError("a smoothed shape reaching outside the drawing, at %r" % ((across, down),))
    shares = {}
    for row, edges in edges_by_row(outlines, height):
        for subrow in range(SMOOTH_SUBROWS):
            for entered, leaving in spans(edges, row + (subrow + HALF_PIXEL) / SMOOTH_SUBROWS):
                for column in range(math.floor(entered), math.ceil(leaving)):
                    place_index = row * width + column
                    overlap = min(leaving, column + 1) - max(entered, column)
                    shares[place_index] = shares.get(place_index, 0.0) + overlap / SMOOTH_SUBROWS
    return [(place_index, min(1.0, share)) for place_index, share in sorted(shares.items())]


class Canvas:
    """A drawing's pixels as they are painted, each channel multiplied by
    the pixel's opacity, all clear to begin with, SCALE of them to each of
    the drawing's own across and down."""

    def __init__(self, width, height, scale=1):
        self.width = width
        self.height = height
        self.scale = scale
        self.channels = [[0.0] * (width * height) for _ in range(4)]

    def paint(self, covered, color):
        """Lays COLOR, (red, green, blue), over the pixels COVERED names,
        each by its share."""
        shares = [channel / BYTE_MAX for channel in color] + [1.0]
        for place_index, share in covered:
            for channel, value in zip(self.channels, shares):
                channel[place_index] = value * share + channel[place_index] * (1.0 - share)

    def pixels(self):
        """The pixels, row after row, each 0xAARRGGBB; 0x00000000 where the
        opacity rounds to none."""
        pixels = []
        for red, green, blue, opacity in zip(*self.channels):
            opacity_byte = to_byte(opacity)
            if opacity_byte == 0:
                pixels.append(0)
                continue
            red_byte, green_byte, blue_byte = (to_byte(channel / opacity) for channel in (red, green, blue))
            pixels.append(opacity_byte << ALPHA_SHIFT | red_byte << RED_SHIFT | green_byte << GREEN_SHIFT | blue_byte)
        return pixels


def to_byte(share):
    """SHARE, from 0 to 1, as a byte from 0 to 255, rounded half up."""
    return min(BYTE_MAX, max(0, int(share * BYTE_MAX + HALF_PIXEL)))


def checked_name(element):
    """ELEMENT's name without its namespace. Raises DrawingError for an
    element this doesn't read or an attribute it doesn't."""
    if not element.tag.startswith(SVG_NAMESPACE) or element.tag[len(SVG_NAMESPACE):] not in ATTRIBUTES:
        raise DrawingError("an element %s, where only svg, g, rect and path are read" % element.tag)
    name = element.tag[len(SVG_NAMESPACE):]
    unread = set(element.attrib) - ATTRIBUTES[name]
    if unread:
        raise DrawingError("a %s with %s, which isn't read" % (name, ", ".join(sorted(unread))))
    return name


def paint_element(element, style, canvas):
    """Paints ELEMENT, a g, rect or path, and everything in it onto CANVAS,
    STYLE being what the elements round it pass on."""
    name = checked_name(element)
    fill = element.get("fill", style.fill)
    smooth = style.smooth
    if "shape-rendering" in element.attrib:
        smooth = smoothing_of(element.get("shape-rendering"))
    if name == "g":
        inner = Style(fill, smooth, compose(style.transform, transform_of(element.get("transform", ""))))
        for child in element:
            paint_element(child, inner, canvas)
        return
    if len(element):
        raise DrawingError("a %s with elements in it" % name)
    cover = smooth_cover if smooth else crisp_cover
    if name == "rect":
        left, top, width, height = (float(element.get(key)) for key in ("x", "y", "width", "height"))
        corners = [(left, top), (left + width, top), (left + width, top + height), (left, top + height)]
        outline = [place(style.transform, corner) for corner in corners]
        if fill != NO_PAINT:
            canvas.paint(cover([outline], canvas.width, canvas.height), color_of(fill))
        return
    if name != "path":
        raise DrawingError("an svg element inside the drawing")
    transform = compose(style.transform, transform_of(element.get("transform", "")))
    subpaths = subpaths_of(element.get("d", ""), transform)
    if fill != NO_PAINT:
        canvas.paint(cover([points for points, _ in subpaths], canvas.width, canvas.height), color_of(fill))
    stroke = element.get("stroke", NO_PAINT)
    if stroke != NO_PAINT:
        scale = canvas.scale
        if smooth or transform[:2] != (scale, scale):
            raise DrawingError("a stroke smoothed or scaled, where only crisp ones at their own size are read")
        # Its lines are read in the drawing's own pixels, where they run
        # through pixels' middles.
        own = subpaths_of(element.get("d", ""), (1.0, 1.0, transform[2] / scale, transform[3] / scale))
        if slanted(own):
            if scale != 1:
                raise DrawingError("a slanted stroke drawn larger, where only ones at their own size are read")
            covered = crisp_cover(mitered_outlines(own), canvas.width, canvas.height)
        elif scale == 1:
            covered = stroke_cover(own, canvas.width, canvas.height)
        else:
            covered = crisp_cover(stroke_outlines(own, scale), canvas.width, canvas.height)
        canvas.paint(covered, color_of(stroke))


def smoothing_of(value):
    """Whether shape-rendering VALUE smooths edges. Raises DrawingError for
    a value other than crispEdges and geometricPrecision."""
    if value not in SMOOTHING:
        raise DrawingError("a shape-rendering %r, where only %s are read" % (value, " and ".join(SMOOTHING)))
    return SMOOTHING[value]


def rasterize(data, scale=1):
    """The drawing the SVG file DATA holds, SCALE pixels to each of its own,
    as (its width, its height, its pixels row after row, each 0xAARRGGBB).
    SCALE is a whole number from 1 up, and 1, the drawing's own size, unless
    it is given. Raises DrawingError for a file written otherwise than the
    module's docstring says, and ValueError for another SCALE."""
    if not isinstance(scale, int) or scale < 1:
        raise ValueError("a scale of %r, where only whole numbers from 1 up are drawn" % (scale,))
    # The file is the kit's own, from this tree (interface_kit.py), so the
    # standard library's parser reads it (docs/adr/0008).
    try:
        root = ElementTree.fromstring(data)
    except ElementTree.ParseError as error:
        raise DrawingError("a file that isn't XML: %s" % error) from error
    if checked_name(root) != "svg":
        raise DrawingError("a file whose outermost element isn't svg")
    width_text, height_text = root.get("width", ""), root.get("height", "")
    if not (WHOLE_PIXELS.match(width_text) and WHOLE_PIXELS.match(height_text)):
        raise DrawingError("a drawing without a width and a height in whole pixels")
    width, height = int(width_text), int(height_text)
    if numbers_of(root.get("viewBox", "")) != [0.0, 0.0, float(width), float(height)]:
        raise DrawingError("a drawing whose viewBox isn't 0 0 %d %d" % (width, height))
    if "shape-rendering" not in root.attrib:
        raise DrawingError("a drawing that doesn't say how its edges are drawn")
    canvas = Canvas(width * scale, height * scale, scale)
    style = Style(DEFAULT_FILL, smoothing_of(root.get("shape-rendering")), (float(scale), float(scale), 0.0, 0.0))
    for child in root:
        paint_element(child, style, canvas)
    return width * scale, height * scale, canvas.pixels()

#!/usr/bin/env python3
"""Tests of svg_pictures.py: crisp shapes paint the pixels whose middles
they hold, a group passes its fill and transform on, a stroke paints the
pixels its lines run through as WebKit does, a smoothed shape covers each pixel
by its share, a curve's covered area is the shape's, later shapes lie over
earlier ones, and every drawing written otherwise is refused.

    python3 scripts/build/svg_pictures_test.py
"""

import math
import unittest

import svg_pictures

# What the drawings in these tests are written with.
OPEN = '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" shape-rendering="%s">'
CLOSE = "</svg>"
# A pixel nothing is painted on.
CLEAR = 0x00000000
# An opaque black pixel.
BLACK = 0xFF000000
# The magic number for a circle of four cubic curves: how far each
# control stands from its end, as a share of the radius.
CIRCLE_CONTROL = 4 * (math.sqrt(2) - 1) / 3
# How near a covered area comes to the shape's, in pixels.
AREA_TOLERANCE = 0.05


def drawing(width, height, body, rendering="crispEdges"):
    """An SVG file WIDTH by HEIGHT holding BODY, its edges drawn as
    RENDERING says."""
    return (OPEN % (width, height, width, height, rendering) + body + CLOSE).encode("utf-8")


def painted(width, height, body, rendering="crispEdges", scale=1):
    """The pixels of drawing(WIDTH, HEIGHT, BODY, RENDERING), drawn SCALE
    pixels to each of its own, that aren't clear, as a dict from (column,
    row) to the pixel."""
    drawn_width, drawn_height, pixels = svg_pictures.rasterize(drawing(width, height, body, rendering), scale)
    assert (drawn_width, drawn_height) == (width * scale, height * scale)
    return {(index % drawn_width, index // drawn_width): pixel for index, pixel in enumerate(pixels) if pixel != CLEAR}


def covered_area(width, height, body):
    """The pixels' opacity in a smoothed drawing of BODY, summed, in
    pixels."""
    _, _, pixels = svg_pictures.rasterize(drawing(width, height, body, "geometricPrecision"))
    return sum((pixel >> svg_pictures.ALPHA_SHIFT) / svg_pictures.BYTE_MAX for pixel in pixels)


class CrispTest(unittest.TestCase):
    """Shapes whose edges are crisp."""

    def test_rect(self):
        """A rectangle paints its pixels in its color and nothing else."""
        self.assertEqual(painted(4, 3, '<rect x="1" y="1" width="2" height="1" fill="#102030"/>'),
                         {(1, 1): 0xFF102030, (2, 1): 0xFF102030})

    def test_off_the_grid(self):
        """A shape off the grid paints the pixels whose middles it holds,
        and none it only reaches into."""
        self.assertEqual(set(painted(4, 1, '<path d="M0.6 0H2.6V1H0.6Z"/>')), {(1, 0), (2, 0)})
        self.assertEqual(set(painted(4, 1, '<path d="M0.4 0H2.4V1H0.4Z"/>')), {(0, 0), (1, 0)})

    def test_group(self):
        """A group's fill and its transform reach the shapes inside it, a
        short color stands for its digits twice, and a shape without a fill
        anywhere is black."""
        body = ('<g fill="#abc" transform="translate(1 1)"><rect x="0" y="0" width="1" height="1"/></g>'
                '<g transform="translate(1 0) scale(2)"><path d="M1 0H2V1H1Z"/></g>')
        self.assertEqual(painted(4, 2, body), {(1, 1): 0xFFAABBCC, (3, 0): BLACK, (3, 1): BLACK})

    def test_holes(self):
        """A path's subpaths fill by the nonzero rule: one wound against
        the other leaves a hole."""
        body = '<path d="M0 0H3V3H0Z M1 1V2H2V1Z"/>'
        self.assertEqual(set(painted(3, 3, body)), {(0, 0), (1, 0), (2, 0), (0, 1), (2, 1), (0, 2), (1, 2), (2, 2)})

    def test_open_stroke(self):
        """An open stroke paints the pixels its lines run through, an end on
        a pixel's edge counting to the pixel above it or right of it, as
        WebKit paints it."""
        body = '<path fill="none" stroke="#f00" d="M0.5 1V3.5H3"/>'
        self.assertEqual(painted(5, 5, body), {(0, 0): 0xFFFF0000, (0, 1): 0xFFFF0000, (0, 2): 0xFFFF0000,
                                               (0, 3): 0xFFFF0000, (1, 3): 0xFFFF0000, (2, 3): 0xFFFF0000,
                                               (3, 3): 0xFFFF0000})

    def test_closed_stroke(self):
        """A closed stroke paints a ring through its corners."""
        body = '<path fill="none" stroke="#000" d="M1.5 1.5H3.5V3.5H1.5Z"/>'
        ring = {(column, row) for column in range(1, 4) for row in range(1, 4)} - {(2, 2)}
        self.assertEqual(set(painted(5, 5, body)), ring)

    def test_middle_on_an_edge(self):
        """A pixel whose middle lies on an edge is painted on either side of
        the shape, as WebKit paints the kit's signs: the slanted edge from
        (4, 0) to (0, 4) runs through the middles of the pixels whose column
        and row add up to 3."""
        self.assertEqual(set(painted(4, 4, '<path d="M0 0H4L0 4Z"/>')),
                         {(column, row) for column in range(4) for row in range(4) if column + row <= 3})

    def test_path_transform(self):
        """A path's own transform moves it after its group's."""
        body = '<g transform="translate(1 0)"><path transform="translate(1 1)" d="M0 0H1V1H0Z"/></g>'
        self.assertEqual(set(painted(3, 2, body)), {(2, 1)})

    def test_slanted_stroke(self):
        """A closed stroke with slanted lines paints the pixels whose middles
        its outline holds, its corners mitered: a diamond through the middles
        of eight pixels paints those eight."""
        body = '<path fill="none" stroke="#000" d="M2.5 0.5L4.5 2.5L2.5 4.5L0.5 2.5Z"/>'
        self.assertEqual(set(painted(5, 5, body)), {(2, 0), (3, 1), (4, 2), (3, 3), (2, 4), (1, 3), (0, 2), (1, 1)})

    def test_mitered_corner(self):
        """Where a slanted line meets one across, the miter reaches past the
        corner by the share of half the stroke the turn gives it."""
        body = '<path fill="none" stroke="#000" d="M0.5 0.5H3.5L5.5 2.5V5.5H0.5Z"/>'
        pixels = set(painted(7, 7, body))
        self.assertTrue({(0, 0), (1, 0), (2, 0), (3, 0), (4, 1), (5, 2), (5, 5), (0, 5)} <= pixels)
        self.assertNotIn((4, 0), pixels)
        self.assertNotIn((3, 1), pixels)


class SmoothTest(unittest.TestCase):
    """Shapes whose edges are smoothed."""

    def test_half_pixels(self):
        """A square half a pixel off the grid covers half of each pixel it
        reaches."""
        self.assertEqual(painted(2, 1, '<path d="M0.5 0H1.5V1H0.5Z"/>', "geometricPrecision"),
                         {(0, 0): 0x80000000, (1, 0): 0x80000000})

    def test_overlap(self):
        """A pixel two subpaths cover the same way round counts once, by the
        nonzero rule."""
        body = '<path d="M0.5 0H1.5V1H0.5Z M0.5 0H1.5V1H0.5Z"/>'
        self.assertEqual(painted(2, 1, body, "geometricPrecision"), {(0, 0): 0x80000000, (1, 0): 0x80000000})

    def test_triangle(self):
        """A triangle's edges across several columns cover its area, two
        columns a row or eight, a pixel inside it wholly and one beyond it
        not at all."""
        body = '<path d="M1 1H9L1 5Z"/>'
        self.assertAlmostEqual(covered_area(10, 6, body), 16.0, delta=AREA_TOLERANCE)
        self.assertAlmostEqual(covered_area(10, 3, '<path d="M1 1H9L1 2Z"/>'), 4.0, delta=AREA_TOLERANCE)
        pixels = painted(10, 6, body, "geometricPrecision")
        self.assertEqual(pixels[(2, 2)], BLACK)
        self.assertNotIn((8, 4), pixels)

    def test_circle(self):
        """A circle of four cubic curves covers a circle's area."""
        radius, middle = 3.0, 4.0
        reach = radius * CIRCLE_CONTROL
        top, bottom, left, right = middle - radius, middle + radius, middle - radius, middle + radius
        body = ('<path d="M%g %g C%g %g %g %g %g %g C%g %g %g %g %g %g C%g %g %g %g %g %g C%g %g %g %g %g %gZ"/>' % (
            middle, top,
            middle + reach, top, right, middle - reach, right, middle,
            right, middle + reach, middle + reach, bottom, middle, bottom,
            middle - reach, bottom, left, middle + reach, left, middle,
            left, middle - reach, middle - reach, top, middle, top))
        self.assertAlmostEqual(covered_area(8, 8, body), math.pi * radius * radius, delta=AREA_TOLERANCE)

    def test_over(self):
        """A later shape lies over an earlier one, mixed in by its share."""
        body = ('<g shape-rendering="crispEdges"><rect x="0" y="0" width="1" height="1"/></g>'
                '<path fill="#fff" d="M0.5 0H1V1H0.5Z"/>')
        self.assertEqual(painted(1, 1, body, "geometricPrecision"), {(0, 0): 0xFF808080})


class ScaledTest(unittest.TestCase):
    """Drawings drawn several pixels to each of their own, against the pixels
    WebKit paints when a page shows them at that size."""

    def test_rect(self):
        """A crisp rectangle covers a square of the scale for each of its
        pixels."""
        self.assertEqual(set(painted(3, 2, '<rect x="1" y="0" width="1" height="1"/>', scale=2)),
                         {(2, 0), (3, 0), (2, 1), (3, 1)})

    def test_open_stroke(self):
        """An open stroke paints its outline, a pixel of the drawing wide,
        joined square at its corner and with no pixel past its ends."""
        body = '<path fill="none" stroke="#000" d="M0.5 1V3.5H3"/>'
        down = {(column, row) for column in (0, 1) for row in range(2, 8)}
        across = {(column, row) for column in range(0, 6) for row in (6, 7)}
        self.assertEqual(set(painted(5, 5, body, scale=2)), down | across)

    def test_closed_stroke(self):
        """A closed stroke paints a ring a pixel of the drawing wide."""
        body = '<path fill="none" stroke="#000" d="M1.5 1.5H3.5V3.5H1.5Z"/>'
        ring = {(column, row) for column in range(2, 8) for row in range(2, 8)} - {(4, 4), (5, 4), (4, 5), (5, 5)}
        self.assertEqual(set(painted(5, 5, body, scale=2)), ring)

    def test_smooth(self):
        """A smoothed square half a pixel off the drawing's grid covers whole
        pixels at twice its size."""
        self.assertEqual(painted(2, 1, '<path d="M0.5 0H1.5V1H0.5Z"/>', "geometricPrecision", 2),
                         {(1, 0): BLACK, (2, 0): BLACK, (1, 1): BLACK, (2, 1): BLACK})

    def test_refused(self):
        """A scale other than a whole number from 1 up is refused, and a
        stroke a group scales still is."""
        for scale in (0, 1.5, -2):
            with self.subTest(scale=scale), self.assertRaises(ValueError):
                svg_pictures.rasterize(drawing(1, 1, ""), scale)
        with self.assertRaises(svg_pictures.DrawingError):
            painted(4, 4, '<g transform="scale(2)"><path fill="none" stroke="#000" d="M0 0.5H1"/></g>', scale=2)
        with self.assertRaises(svg_pictures.DrawingError):
            painted(5, 5, '<path fill="none" stroke="#000" d="M2.5 0.5L4.5 2.5L2.5 4.5L0.5 2.5Z"/>', scale=2)


class RefusedTest(unittest.TestCase):
    """Drawings written otherwise than the module reads."""

    def test_refused(self):
        """Each is refused with a reason rather than drawn wrong."""
        crisp = [
            '<circle cx="1" cy="1" r="1"/>',
            '<rect x="0" y="0" width="1" height="1" opacity="0.5"/>',
            '<path d="m0 0h1v1z"/>',
            '<path d="M0 0Q1 1 2 0Z"/>',
            '<path d="M0 0H1 V"/>',
            '<path d="H1V1Z"/>',
            '<path fill="none" stroke="#000" d="M0 0L2 2"/>',
            '<path fill="none" stroke="#000" d="M0.5 0.5L3.5 0.5L0.5 1.5Z"/>',
            '<path transform="rotate(45)" d="M0 0H1V1H0Z"/>',
            '<path fill="none" stroke="#000" d="M0 1H2"/>',
            '<path fill="none" stroke="#000" d="M0 0.5H2H1"/>',
            '<g transform="scale(2)"><path fill="none" stroke="#000" d="M0 0.5H1"/></g>',
            '<g transform="rotate(45)"><rect x="0" y="0" width="1" height="1"/></g>',
            '<rect x="0" y="0" width="1" height="1" fill="red"/>',
            '<g shape-rendering="optimizeSpeed"/>',
            '<rect x="0" y="0" width="1" height="1"><rect x="0" y="0" width="1" height="1"/></rect>',
        ]
        smooth = [
            '<path fill="none" stroke="#000" d="M0 0.5H2"/>',
            '<path d="M0 0H5V1H0Z"/>',
        ]
        files = [drawing(4, 4, body) for body in crisp] + [drawing(4, 4, body, "geometricPrecision") for body in smooth]
        files += [b"<svg", b'<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4" viewBox="0 0 4 4"/>',
                  b'<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4" viewBox="0 0 8 8" '
                  b'shape-rendering="crispEdges"/>',
                  b'<svg xmlns="http://www.w3.org/2000/svg" width="4.5" height="4" viewBox="0 0 4.5 4" '
                  b'shape-rendering="crispEdges"/>',
                  b'<g xmlns="http://www.w3.org/2000/svg"/>']
        for data in files:
            with self.subTest(data=data), self.assertRaises(svg_pictures.DrawingError):
                svg_pictures.rasterize(data)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Tests of kit_edges.py: a pattern drawn widened, as previously-admin/design/edges.py
draws one, comes back out as the pattern, a drawing
whose middle varies is refused, and the header names each edge.

    python3 scripts/build/kit_edges_test.py
"""

import unittest

import kit_edges

# A pattern as previously-admin/design/edges.py writes one: W white, D dark gray, K black, a
# dot where nothing is drawn.
RAISED = ("WWWWK",
          "W..DK",
          "W..DK",
          "WDDDK",
          "WKKKK")
COLORS = {"W": "FFFFFF", "D": "555555", "K": "000000"}
# How many pixels the middle becomes, as in previously-admin/design/edges.py.
MIDDLE = 10


def drawing(rows, middle=MIDDLE):
    """ROWS widened and drawn as previously-admin/design/edges.py draws an edge."""
    widened = [row[:2] + row[2] * middle + row[3:] for row in rows]
    widened = widened[:2] + [widened[2]] * middle + widened[3:]
    size = len(widened)
    paths = []
    for letter, color in COLORS.items():
        pixels = "".join("M%d %dh1v1h-1z" % (column, row)
                         for row, line in enumerate(widened)
                         for column, found in enumerate(line) if found == letter)
        paths.append('<path fill="#%s" d="%s"/>' % (color.lower(), pixels))
    return '<svg width="%d" height="%d">%s</svg>' % (size, size, "".join(paths))


class EdgesTest(unittest.TestCase):
    """What a picture gives."""

    def test_pattern_back(self):
        """The widened drawing gives the pattern it was drawn from."""
        expected = [[COLORS.get(letter) for letter in row] for row in RAISED]
        self.assertEqual(kit_edges.pattern(kit_edges.grid(drawing(RAISED))), expected)

    def test_not_widened(self):
        """A middle that is not one row and one column repeated is refused."""
        cells = kit_edges.grid(drawing(RAISED))
        cells[5][5] = "000000"
        with self.assertRaises(kit_edges.EdgeError):
            kit_edges.pattern(cells)

    def test_edge_names(self):
        """Each edge picture among the parts gives its name, and nothing else
        there gives one."""
        files = ["previously-admin/web/parts/edge-groove.svg", "previously-admin/web/parts/edge-raised.svg", "previously-admin/web/parts/radio.png",
                 "previously-admin/web/parts/edge-slot.svg", "previously-admin/web/parts/sub/edge-other.svg", "previously-admin/web/edge-loose.svg"]
        self.assertEqual(kit_edges.edge_names(files), ["groove", "raised", "slot"])

    def test_header(self):
        """Each edge as a constant, a clear pixel by name."""
        text = kit_edges.header({"raised": kit_edges.pattern(kit_edges.grid(drawing(RAISED)))}, "a test")
        self.assertIn("inline constexpr EdgePattern kEdgeRaised{{", text)
        self.assertIn("{0xFFFFFFU, kEdgeClear, kEdgeClear, 0x555555U, 0x000000U},", text)


if __name__ == "__main__":
    unittest.main()

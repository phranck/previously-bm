#!/usr/bin/env python3
"""Tests of kit_tokens.py and interface_kit.py: the colors and lengths of
a stylesheet's :root rules become constants named after their properties,
nothing else does, a property declared twice must agree with itself, and
a kit file is read out of this tree, a changed header replaces its file
whole, an unchanged one takes the current time, and the kit's stylesheet
keeps a notification message's line breaks, where the kernel breaks its
lines too.

    python3 scripts/build/kit_tokens_test.py
"""

import os
import re
import tempfile
import unittest

import interface_kit
import kit_tokens

# The rule a notification's message is set by in the kit's stylesheet, and
# its body.
MESSAGE_RULE = re.compile(r"nx-notification \.message\s*\{([^}]*)\}")
# The declaration that keeps a message's line breaks, each starting a line.
KEEPS_LINE_BREAKS = re.compile(r"white-space\s*:\s*pre-line\s*(;|$)")
# A file time long past, in nanoseconds since 1970: 2001-09-09, older than
# any time a build writes, so a file set to it reads as made before its inputs.
AN_OLD_TIME_NS = 1_000_000_000_000_000_000

STYLESHEET = """
/* --ignored: #123456; in a comment */
:root {
  --white: #ffffff;       /* a color */
  --text-size: 12px;
  --lamp-live-start: #16782B;
  --Workspace: url("parts/Workspace.png");
  --lifted: .45;
  --sunken: var(--edge-sunken) 2 / 2px / 0 stretch;
}
.panel { --not-root: #000000; }
:root {
  --white: #ffffff;
}
"""


class TokensTest(unittest.TestCase):
    """What the stylesheet gives."""

    def test_colors_and_lengths(self):
        """Colors and whole pixels of :root, in order, and nothing else."""
        found = kit_tokens.tokens(STYLESHEET)
        self.assertEqual(list(found), ["kWhite", "kTextSize", "kLampLiveStart"])
        self.assertEqual(found["kWhite"][:2], ("std::uint32_t", "0xFFFFFFU"))
        self.assertEqual(found["kTextSize"][:2], ("int", "12"))
        self.assertEqual(found["kLampLiveStart"][1], "0x16782BU")

    def test_sums(self):
        """A reference to a length, or a sum or difference of lengths, is
        that many pixels, wherever the lengths it names are declared."""
        found = kit_tokens.tokens(""":root {
          --height: calc(var(--bar) + var(--shadow));
          --bar: 19px;
          --shadow: 2px;
          --inner: calc(var(--height) - 1px);
          --same: var(--bar);
          --scaled: calc(var(--bar) * 2);
          --loop: var(--loop);
        }""")
        self.assertEqual(found["kHeight"][:2], ("int", "21"))
        self.assertEqual(found["kInner"][:2], ("int", "20"))
        self.assertEqual(found["kSame"][:2], ("int", "19"))
        self.assertNotIn("kScaled", found)
        self.assertNotIn("kLoop", found)

    def test_color_references(self):
        """A reference to a color is that color's constant, after the colors,
        so a property naming a color declared below it compiles; a reference
        to anything else is left out."""
        found = kit_tokens.tokens(""":root {
          --bar-face: var(--black);
          --black: #000000;
          --picture: url("parts/x.png");
          --bar-picture: var(--picture);
          --bar-none: var(--none);
        }""")
        self.assertEqual(found["kBarFace"][:2], ("std::uint32_t", "kBlack"))
        self.assertEqual(list(found), ["kBlack", "kBarFace"])

    def test_color_stops(self):
        """A vertical gradient of hard color stops is its stops, after the
        colors it names, and one that blends anywhere is left out."""
        found = kit_tokens.tokens(""":root {
          --bar-face: linear-gradient(to bottom,
            var(--black) 0 var(--bar), #808080 var(--bar) calc(var(--bar) + 1px));
          --black: #000000;
          --bar: 19px;
          --soft: linear-gradient(to bottom, var(--black) 0 4px, #ffffff 6px 8px);
          --across: linear-gradient(to right, var(--black) 0 4px, #ffffff 4px 8px);
          --unknown: linear-gradient(to bottom, var(--none) 0 4px);
        }""")
        self.assertEqual(found["kBarFace"][:2],
                         ("std::array<ColorStop, 2>", "{{{kBlack, 0, 19}, {0x808080U, 19, 20}}}"))
        self.assertEqual(list(found)[-1], "kBarFace")
        for left_out in ("kSoft", "kAcross", "kUnknown"):
            self.assertNotIn(left_out, found)

    def test_checker(self):
        """A repeating conic gradient of two colors a quarter each, in tiles
        of a stated size, is a checker after the colors it names; one without
        a tile, or of another shape, is left out."""
        found = kit_tokens.tokens(""":root {
          --trough: repeating-conic-gradient(var(--dark) 0 25%, var(--light) 0 50%) 0 0 / 2px 2px;
          --dark: #555555;
          --light: #aaaaaa;
          --dither: repeating-conic-gradient(var(--dark) 0% 25%, var(--light) 0% 50%);
          --uneven: repeating-conic-gradient(var(--dark) 0 25%, var(--light) 0 50%) 0 0 / 2px 3px;
        }""")
        self.assertEqual(found["kTrough"][:2], ("Checker", "{kDark, kLight, 2}"))
        self.assertEqual(list(found)[-1], "kTrough")
        self.assertNotIn("kDither", found)
        self.assertNotIn("kUneven", found)

    def test_disagreeing(self):
        """A property declared twice with two values is refused."""
        with self.assertRaises(kit_tokens.TokenError):
            kit_tokens.tokens(":root { --white: #ffffff; }\n:root { --white: #fefefe; }")

    def test_header(self):
        """Each constant with its property and value written above it."""
        text = kit_tokens.header(kit_tokens.tokens(STYLESHEET), "a test")
        self.assertIn("/// `--text-size`: `12px`.\ninline constexpr int kTextSize = 12;", text)
        self.assertIn("namespace prvsly::kit {", text)

    def test_header_of_color_stops(self):
        """A gradient's value is written on one line, and ColorStop is
        declared before it."""
        text = kit_tokens.header(kit_tokens.tokens(""":root {
          --black: #000000;
          --face: linear-gradient(to bottom,
            var(--black) 0 2px);
        }"""), "a test")
        self.assertIn("/// `--face`: `linear-gradient(to bottom, var(--black) 0 2px)`.\n"
                      "inline constexpr std::array<ColorStop, 1> kFace = {{{kBlack, 0, 2}}};", text)
        self.assertLess(text.index("struct ColorStop"), text.index("kFace"))


class WriteTest(unittest.TestCase):
    """How a header reaches its file."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory(prefix="kit-tokens-test.")
        self.path = os.path.join(self.folder.name, "header.hpp")

    def tearDown(self):
        self.folder.cleanup()

    def test_a_changed_header_replaces_its_file_whole(self):
        """A changed header is a new file put in the old one's place, so a
        make that reads the old one while another writes reads all of it."""
        kit_tokens.write_if_changed(self.path, "old\n")
        with open(self.path, encoding="utf-8") as reading:
            kit_tokens.write_if_changed(self.path, "new\n")
            self.assertEqual(reading.read(), "old\n")
        with open(self.path, encoding="utf-8") as written:
            self.assertEqual(written.read(), "new\n")
        self.assertEqual(os.listdir(self.folder.name), ["header.hpp"])

    def test_an_unchanged_header_takes_the_current_time(self):
        """A header that holds the text already stays the same file and takes
        the current time. make ran the generator because an input is newer
        than the header, so the header has to be newer afterwards, or make -q,
        which release_inputs.py asks before a card, never finds the kernel
        current."""
        kit_tokens.write_if_changed(self.path, "same\n")
        os.utime(self.path, ns=(AN_OLD_TIME_NS, AN_OLD_TIME_NS))
        before = os.stat(self.path)
        kit_tokens.write_if_changed(self.path, "same\n")
        after = os.stat(self.path)
        self.assertEqual(before.st_ino, after.st_ino)
        self.assertGreater(after.st_mtime_ns, before.st_mtime_ns)
        with open(self.path, encoding="utf-8") as written:
            self.assertEqual(written.read(), "same\n")


class KitTest(unittest.TestCase):
    """Where a kit file is read from."""

    def test_a_file_of_the_tree(self):
        """A file of the tree is found by its path from the root."""
        self.assertTrue(interface_kit.kit_file("previously-admin/web/index.html").endswith("previously-admin/web/index.html"))

    def test_a_file_the_tree_lacks(self):
        """A file the tree doesn't hold is refused with a message."""
        with self.assertRaises(interface_kit.KitError):
            interface_kit.kit_file("previously-admin/web/no-such-file.css")

    def test_files_of_a_folder(self):
        """Every file below a folder is listed, sorted, by its path from the
        root."""
        files = interface_kit.kit_files("previously-admin/web")
        self.assertEqual(files, sorted(files))
        self.assertIn("previously-admin/web/index.html", files)


class StylesheetTest(unittest.TestCase):
    """What the kit's stylesheet, read as the build reads it, holds for the
    kernel's drawing."""

    def test_a_notifications_message_keeps_its_line_breaks(self):
        """nx-notification's message keeps its line breaks, which is where
        interface/f12/notifications.cpp starts a new line of a message, so the
        kernel and the mockup measured in WebKit break it alike."""
        with open(interface_kit.kit_file(kit_tokens.STYLESHEET), encoding="utf-8") as stylesheet:
            rules = kit_tokens.COMMENT.sub("", stylesheet.read())
        rule = MESSAGE_RULE.search(rules)
        self.assertIsNotNone(rule, "the kit's stylesheet has no rule for a notification's message")
        self.assertRegex(rule.group(1).strip(), KEEPS_LINE_BREAKS)


if __name__ == "__main__":
    unittest.main()

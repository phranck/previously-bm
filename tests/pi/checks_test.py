#!/usr/bin/env python3
"""Tests of checks.py's logic that needs no Pi: reading the stream and the
speed lines, finding the title bar, the pointer and the drag, and counting the
pixels in which two pictures differ with ImageMagick.

    python3 tests/pi/checks_test.py

The tests of the pictures need ImageMagick's magick on the PATH and are
skipped where it is not. Only Python's standard library is needed besides
(docs/adr/0008).
"""

import shutil
import tempfile
import unittest
import unittest.mock

import checks
import screens
import testloop
from screens import recording

# A screenshot of next4's Workspace with a File Viewer whose title bar runs from 178, 213 for 604
# pixels and whose frame is 468 rows high, with the NeXTdimension's picture. Recorded on November 12, 2026.
FILE_VIEWER = "next4-2026-11-12-file-viewer.ppm.gz"
# The File Viewer's title bar and height in that recording, as measured on it.
FILE_VIEWER_BAR = (178, 213, 604)
FILE_VIEWER_HEIGHT = 468
# The Workspace on next4 with a File Viewer, recorded on November 4, 2026.
WORKSPACE_RECORDING = "next4-2026-11-04-workspace.ppm.gz"
# The File Viewer's title bar in that recording, as measured on it.
WORKSPACE_FIRST_BAR = (355, 62, 604)
# NeXTSTEP's Workspace menu's width and the rows of its black title, in pixels: `92` and `20`.
MENU_WIDTH = 92
MENU_TITLE_ROWS = 20

# The size of the pictures these tests make: `1120` by `832`, a screenshot's.
WIDTH = 1120
HEIGHT = 832
# The gray of the background of the pictures these tests make, NeXTSTEP's desktop's.
BACKGROUND = bytes((0x55, 0x55, 0x77))
# A white pixel.
WHITE = b"\xff\xff\xff"


def picture(width=WIDTH, height=HEIGHT, fill=BACKGROUND):
    """A binary PPM of WIDTH by HEIGHT pixels of FILL, as a bytearray of its pixels and its header."""
    return bytearray(b"P6\n%d %d\n255\n" % (width, height) + fill * (width * height))


def header_length(ppm):
    """The bytes of the header of the binary PPM PPM, which the pixels follow."""
    return len(b"\n".join(bytes(ppm).split(b"\n", 3)[:3])) + 1


def paint(ppm, left, top, right, bottom, colour):
    """Paints the box LEFT, TOP to RIGHT, BOTTOM (both excluded) of PPM, made by picture(), in COLOUR."""
    width, _, _ = screens.picture(bytes(ppm))
    start = header_length(ppm)
    for row in range(top, bottom):
        offset = start + (row * width + left) * checks.PIXEL_BYTES
        ppm[offset:offset + (right - left) * checks.PIXEL_BYTES] = colour * (right - left)
    return ppm


class StreamTest(unittest.TestCase):
    """The cores' load is read from the stream's data lines and averaged per core."""

    def test_only_data_lines_with_a_list_of_cores_count(self):
        lines = [
            "event: cores",
            'data: {"cores":[0.0,100.0,97.8,0.0]}',
            "",
            "event: rest",
            'data: {"model":"Raspberry Pi 4","load":{"one":1.0,"cores":4}}',
            'data: {"cores":null}',
            "data: not json",
            'data: {"cores":[2.0,90.0,95.0,1.0]}',
        ]
        self.assertEqual(checks.core_readings(lines), [[0.0, 100.0, 97.8, 0.0], [2.0, 90.0, 95.0, 1.0]])

    def test_each_core_is_averaged_over_the_readings(self):
        self.assertEqual(checks.mean_loads([[0.0, 100.0], [2.0, 90.0]]), [1.0, 95.0])
        self.assertEqual(checks.mean_loads([]), [])

    def test_the_loads_are_printed_with_one_place(self):
        self.assertEqual(checks.loads_text([0.0, 99.96, 1.04, 0.0]), "0.0 100.0 1.0 0.0")
        self.assertEqual(checks.loads_text([]), "none")


class SpeedLineTest(unittest.TestCase):
    """The speed lines are read from the log with and without a NeXTdimension, and summed up as ranges."""

    LOG = ("Nov 12 10:34:40.19 prvsly: speed 46%, i860 45%, ARM 1500 MHz 69 C; frames 19% network 0%\n"
           "Nov 12 10:34:45.00 prvsly: something else\n"
           "Nov 12 10:34:50.26 prvsly: speed 47%, i860 46%, ARM 1500 MHz 69 C; frames 19% network 0%\n"
           "Nov 12 10:40:00.00 prvsly: speed 100%, ARM 2400 MHz 50 C; frames 3%\n")

    def test_every_speed_line_is_read_with_the_i860_where_there_is_one(self):
        self.assertEqual(checks.speed_lines(self.LOG), [(46, 45), (47, 46), (100, None)])

    def test_a_range_is_printed_where_the_lines_differ(self):
        self.assertEqual(checks.speeds_text([(46, 45), (47, 45)]), "speed 46 to 47%, i860 45% (2 lines)")
        self.assertEqual(checks.speeds_text([(100, None)]), "speed 100% (1 lines)")
        self.assertEqual(checks.speeds_text([]), "no speed line")


class TitleBarTest(unittest.TestCase):
    """The File Viewer's title bar and its height are found on the screen."""

    def test_the_file_viewer_is_found_on_a_recorded_screen(self):
        ppm = recording(FILE_VIEWER)
        bar = checks.title_bar(ppm)
        self.assertEqual(bar, FILE_VIEWER_BAR)
        self.assertEqual(checks.window_height(ppm, bar[0], bar[1]), FILE_VIEWER_HEIGHT)

    def test_the_file_viewer_is_found_where_another_recording_has_it(self):
        self.assertEqual(checks.title_bar(recording(WORKSPACE_RECORDING)), WORKSPACE_FIRST_BAR)

    def test_a_menu_alone_has_no_title_bar(self):
        ppm = paint(picture(), 0, 0, MENU_WIDTH, MENU_TITLE_ROWS, checks.BLACK)
        self.assertIsNone(checks.title_bar(bytes(ppm)))

    def test_a_shorter_run_and_one_right_of_the_dock_are_no_title_bar(self):
        ppm = picture()
        paint(ppm, 10, 5, 10 + checks.TITLE_BAR_MIN - 1, 6, checks.BLACK)
        paint(ppm, checks.DOCK_LEFT - 10, 7, WIDTH, 8, checks.BLACK)
        paint(ppm, 100, 50, 500, 51, checks.BLACK)
        paint(ppm, 100, 50, 101, 150, checks.BLACK)
        self.assertEqual(checks.title_bar(bytes(ppm)), (100, 50, 400))
        self.assertEqual(checks.window_height(bytes(ppm), 100, 50), 100)

    def test_a_run_of_zero_bytes_that_begins_inside_a_pixel_is_taken_from_its_first_whole_pixel(self):
        ppm = picture()
        paint(ppm, 99, 20, 100, 21, b"\x10\x00\x00")
        paint(ppm, 100, 20, 450, 21, checks.BLACK)
        self.assertEqual(checks.title_bar(bytes(ppm)), (100, 20, 350))


class PointerTest(unittest.TestCase):
    """The pointer's target, its box, and the drag's direction towards the middle of the screen."""

    def test_the_pointer_grabs_the_bar_a_third_along_in_its_middle(self):
        self.assertEqual(checks.pointer_target(FILE_VIEWER_BAR), (178 + 604 // 3, 213 + checks.POINTER_DROP))

    def test_the_pointer_is_near_within_its_slack(self):
        self.assertTrue(checks.near((340, 225), (379, 221)))
        self.assertFalse(checks.near((379, 228), (379, 221)))

    def test_the_drag_goes_towards_the_middle(self):
        size = (WIDTH, HEIGHT)
        across, down = checks.DRAG_DISTANCE
        self.assertEqual(checks.drag_direction((10, 10, 600), size), (across, down))
        self.assertEqual(checks.drag_direction((500, 10, 600), size), (-across, down))
        self.assertEqual(checks.drag_direction((10, 600, 600), size), (across, -down))

    # What ImageMagick 7.1.2 lists for a difference on next5 in which the pointer moved and the Finder's text
    # field's cursor blinked.
    OBJECTS = ("Objects (id: bounding-box centroid area mean-color):\n"
               "  0: 1040x832+0+0 519.5,415.5 865171 gray(0)\n"
               "  1: 11x16+431+27 434.6,34.6 94 gray(255)\n"
               "  2: 1x15+238+303 238.0,310.0 15 gray(255)\n")

    def test_the_changed_parts_are_read_and_the_black_one_left_out(self):
        self.assertEqual(checks.changed_parts(self.OBJECTS), [(431, 27, 442, 43, 94), (238, 303, 239, 318, 15)])

    def test_black_in_any_notation_is_the_background(self):
        for color in ("gray(0)", "srgb(0,0,0)", "black", "#000000"):
            self.assertTrue(checks.is_background(color), color)
        for color in ("gray(255)", "srgb(255,255,255)", "white", "gray(0.5)"):
            self.assertFalse(checks.is_background(color), color)

    def test_the_pointer_is_the_largest_part_with_its_neighbors_and_not_a_cursor_further_off(self):
        cursor = (238, 303, 239, 318, 15)
        arrow_tip = (431, 27, 436, 33, 20)
        arrow_rest = (433, 30, 442, 43, 50)
        self.assertEqual(checks.pointer_tip([cursor, arrow_rest, arrow_tip]), (431, 27))
        self.assertEqual(checks.pointer_tip(checks.changed_parts(self.OBJECTS)), (431, 27))
        self.assertIsNone(checks.pointer_tip([]))

    def test_a_crop_keeps_its_pixels(self):
        ppm = paint(picture(), 3, 4, 5, 6, WHITE)
        cropped = checks.crop(bytes(ppm), (3, 4, 6, 7))
        self.assertEqual(screens.picture(cropped), (3, 3, WHITE * 2 + BACKGROUND + WHITE * 2 + BACKGROUND + BACKGROUND * 3))


@unittest.skipUnless(shutil.which("magick"), "ImageMagick's magick is not on the PATH")
class DifferencesTest(unittest.TestCase):
    """ImageMagick counts the pixels in which two pictures differ, and finds the pointer that moved."""

    def setUp(self):
        self.folder = tempfile.mkdtemp(prefix="checks-test-")
        self.addCleanup(shutil.rmtree, self.folder)

    def test_equal_pictures_differ_nowhere(self):
        ppm = bytes(picture(64, 32))
        self.assertEqual(checks.differences(ppm, ppm, self.folder), (0, None))

    def test_one_channel_off_by_one_is_one_pixel(self):
        first = picture(64, 32, b"\x00\x00\x00")
        second = paint(picture(64, 32, b"\x00\x00\x00"), 7, 9, 8, 10, b"\x01\x00\x00")
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder), (1, (7, 9, 8, 10)))

    def test_pixels_apart_are_counted_and_boxed_together(self):
        first = picture(64, 32)
        second = paint(paint(picture(64, 32), 2, 3, 4, 4, WHITE), 40, 20, 41, 22, WHITE)
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder), (4, (2, 3, 41, 22)))

    def test_a_mask_leaves_its_box_out(self):
        first = picture(64, 32)
        second = paint(paint(picture(64, 32), 2, 3, 4, 4, WHITE), 40, 20, 41, 22, WHITE)
        self.assertEqual(checks.differences(bytes(first), bytes(second), self.folder, [(0, 0, 10, 10)]), (2, (40, 20, 41, 22)))

    def test_the_pointer_is_found_where_it_moved_to(self):
        before = paint(picture(), 0, 0, 12, 18, WHITE)
        after = paint(picture(), 300, 200, 312, 218, WHITE)
        self.assertEqual(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder), (300, 200))
        self.assertIsNone(checks.pointer_moved(bytes(before), bytes(before), (0, 0), self.folder))

    def test_a_cursor_blinking_elsewhere_does_not_move_the_pointer(self):
        before = paint(picture(), 0, 0, 12, 18, WHITE)
        after = paint(paint(picture(), 300, 200, 312, 218, WHITE), 100, 600, 101, 615, WHITE)
        self.assertEqual(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder), (300, 200))

    def test_the_dock_is_left_out(self):
        before = picture()
        after = paint(picture(), checks.DOCK_LEFT + 20, 100, checks.DOCK_LEFT + 30, 110, WHITE)
        self.assertIsNone(checks.pointer_moved(bytes(before), bytes(after), (0, 0), self.folder))


class CommandTest(unittest.TestCase):
    """The command line chooses the checks, and nothing reaches a Pi without a session."""

    def test_no_check_named_runs_the_default_ones(self):
        self.assertEqual(checks.chosen_checks([]), list(checks.DEFAULT_CHECKS))

    def test_named_checks_run_in_their_order(self):
        self.assertEqual(checks.chosen_checks(["restart", "cores"]), ["cores", "restart"])

    def test_an_unknown_check_is_refused(self):
        self.assertIsNone(checks.chosen_checks(["cores", "speed"]))

    def test_a_wrong_command_line_prints_the_usage(self):
        with unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main([]), checks.EXIT_USAGE)
            self.assertEqual(checks.main(["next4", "speed", "--who", "me"]), checks.EXIT_USAGE)

    def test_without_a_session_nothing_is_sent(self):
        with unittest.mock.patch.object(testloop, "exchange") as sent, unittest.mock.patch("sys.stderr"):
            self.assertEqual(checks.main(["next4", "cores"]), testloop.EXIT_NO_WHO)
        sent.assert_not_called()


if __name__ == "__main__":
    unittest.main()

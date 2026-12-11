#!/usr/bin/env python3
"""Tests of screens.py against screenshots recorded on the test Pis.

    python3 tests/pi/screens_test.py

Each recording in screens.RECORDINGS_FOLDER is a screenshot of a test Pi's 1120 by 832
picture (core/screenshot/screenshot.h), compressed with gzip. Only Python's
standard library is needed (docs/adr/0008).
"""

import json
import tempfile
import unittest
from unittest import mock

import screens
from screens import recording

# The Power panel as next4.fritz.box shows it, a NeXTstation TurboColor whose
# NeXT icon on the panel is in color. Recorded on November 4, 2026.
TURBOCOLOR_POWER_PANEL = "next4-2026-11-04-power-panel.ppm.gz"
# The Power panel as next5.fritz.box shows it, a monochrome NeXT whose icon on
# the panel is in four grays. Recorded on November 4, 2026.
MONOCHROME_POWER_PANEL = "next5-2026-11-04-power-panel.ppm.gz"
# The Power panel on next5.fritz.box, moved 66 pixels right and down because
# a Workspace panel already occupies the usual place. Recorded on November 4, 2026.
MOVED_POWER_PANEL = "next5-2026-11-04-moved-power-panel.ppm.gz"
# The Workspace with no panel in front of it on next5.fritz.box, recorded on
# November 4, 2026 just before the power key was pressed.
MONOCHROME_WORKSPACE = "next5-2026-11-04-before.ppm.gz"
# The Workspace with no panel in front of it on next4.fritz.box, a NeXTstation
# TurboColor, recorded on November 4, 2026.
TURBOCOLOR_WORKSPACE = "next4-2026-11-04-workspace.ppm.gz"
# The Workspace of NeXTSTEP 2.2, fetched by the admin's setup, on next4.fritz.box, whose menu is a column narrower
# than NeXTSTEP 3.3's. Recorded on November 26, 2026.
NEXTSTEP_2_2_WORKSPACE = "next4-2026-11-26-nextstep-2.2-workspace.ppm.gz"
# The Power panel of NeXTSTEP 2.2 on next4.fritz.box, in front of a Workspace whose menu stays at the top left, unlike
# NeXTSTEP 3.3's. Recorded on November 26, 2026.
NEXTSTEP_2_2_POWER_PANEL = "next4-2026-11-26-nextstep-2.2-power-panel.ppm.gz"
# The No Start Disk panel on next4.fritz.box, recorded on November 6, 2026.
NO_START_DISK_RECORDING = "next4-2026-11-06-no-start-disk.ppm.gz"
# The panels in which OPENSTEP 4.2 and NeXTSTEP 3.3 ask for a language and a keyboard when a disk a card's first start
# fetched starts, on next500 as a monochrome NeXTstation. Recorded on December 8, 2026.
WELCOME_PANEL_RECORDINGS = ("next500-2026-12-08-openstep-4.2-welcome.ppm.gz",
                            "next500-2026-12-08-nextstep-3.3-welcome.ppm.gz")
# The screens.json entries of the Power panel, the Workspace, No Start Disk and the Welcome panel.
POWER_PANEL = "power_panel"
WORKSPACE = "workspace"
NO_START_DISK = "no_start_disk"
WELCOME_PANEL = "welcome_panel"
# The Control Board's picture on next4's display of 1024 by 600, and how far it
# moves an attention panel from the mockup's place: half the 224 columns more,
# and no rows, as it is no taller (AttentionOffset() in
# interface/f12/menu_area.hpp).
WIDE_WIDTH = 1024
WIDE_HEIGHT = 600
WIDE_OFFSET = (112, 0)


class PowerPanelTest(unittest.TestCase):
    """The Power panel is found on every machine type the test Pis run."""

    def test_the_power_panel_is_found_on_every_machine_type(self):
        for name in (MONOCHROME_POWER_PANEL, TURBOCOLOR_POWER_PANEL):
            with self.subTest(recording=name):
                self.assertTrue(screens.shows(recording(name), POWER_PANEL))

    def test_the_power_panel_is_found_wherever_nextstep_places_it(self):
        self.assertTrue(screens.shows(recording(MOVED_POWER_PANEL), POWER_PANEL))

    def test_the_power_panel_of_nextstep_2_2_is_found(self):
        # Its Workspace menu stays in front too, which is why ScreenOf() in
        # emulator/previous/machine/shown_screen.hpp looks for the panel first.
        self.assertTrue(screens.shows(recording(NEXTSTEP_2_2_POWER_PANEL), POWER_PANEL))
        self.assertTrue(screens.shows(recording(NEXTSTEP_2_2_POWER_PANEL), WORKSPACE))

    def test_the_workspace_alone_is_no_power_panel(self):
        self.assertFalse(screens.shows(recording(MONOCHROME_WORKSPACE), POWER_PANEL))


class WorkspaceTest(unittest.TestCase):
    """The Workspace is found on every machine type the test Pis run."""

    def test_the_workspace_is_found_on_every_machine_type(self):
        for name in (MONOCHROME_WORKSPACE, TURBOCOLOR_WORKSPACE):
            with self.subTest(recording=name):
                self.assertTrue(screens.shows(recording(name), WORKSPACE))

    def test_the_workspace_of_nextstep_2_2_is_found(self):
        self.assertTrue(screens.shows(recording(NEXTSTEP_2_2_WORKSPACE), WORKSPACE))

    def test_the_power_panel_is_no_workspace(self):
        for name in (MONOCHROME_POWER_PANEL, TURBOCOLOR_POWER_PANEL):
            with self.subTest(recording=name):
                self.assertFalse(screens.shows(recording(name), WORKSPACE))


class NoStartDiskTest(unittest.TestCase):
    """The No Start Disk fixture is a visual reference, not a polling input."""

    def test_the_recorded_panel_matches_its_visual_reference(self):
        self.assertTrue(screens.shows(recording(NO_START_DISK_RECORDING), NO_START_DISK))

    def test_the_workspace_alone_is_not_no_start_disk(self):
        for name in (MONOCHROME_WORKSPACE, TURBOCOLOR_WORKSPACE):
            with self.subTest(recording=name):
                self.assertFalse(screens.shows(recording(name), NO_START_DISK))

    def test_the_panel_is_found_where_a_wider_picture_centers_it(self):
        recorded = recording(NO_START_DISK_RECORDING)
        right, down = screens.attention_offset(WIDE_WIDTH, WIDE_HEIGHT)
        self.assertEqual((right, down), WIDE_OFFSET)
        self.assertTrue(screens.shows(moved_into(recorded, WIDE_WIDTH, WIDE_HEIGHT, right, down), NO_START_DISK))
        self.assertFalse(screens.shows(moved_into(recorded, WIDE_WIDTH, WIDE_HEIGHT, 0, 0), NO_START_DISK))


class WelcomePanelTest(unittest.TestCase):
    """The Welcome panel of NeXTSTEP 3.3 and OPENSTEP 4.2 is found and told apart from the Workspace."""

    def test_the_panel_is_found_in_both_systems(self):
        for name in WELCOME_PANEL_RECORDINGS:
            with self.subTest(recording=name):
                self.assertTrue(screens.shows(recording(name), WELCOME_PANEL))
                self.assertFalse(screens.shows(recording(name), WORKSPACE))

    def test_the_workspace_is_no_welcome_panel(self):
        for name in (MONOCHROME_WORKSPACE, TURBOCOLOR_WORKSPACE, NEXTSTEP_2_2_WORKSPACE):
            with self.subTest(recording=name):
                self.assertFalse(screens.shows(recording(name), WELCOME_PANEL))


class MenuTitleTest(unittest.TestCase):
    """The Control Board's title bar is found where the mockup's layout puts the menu, at its edges as the menu draws them."""

    def test_a_half_rounds_up_as_the_menu_rounds_it(self):
        self.assertEqual([screens.layout_pixel(value) for value in (0.5, 2.5, 118.188, 118.5)], [1, 3, 118, 119])

    def test_the_region_follows_the_menu_frame_and_its_first_entry(self):
        layout = {"menu": {"frame": [8, 8, 110.5, 262], "entries": [[9, 28.5, 108.5, 20]]}}
        with tempfile.NamedTemporaryFile("w", suffix=".json", encoding="utf-8") as layout_file:
            json.dump(layout, layout_file)
            layout_file.flush()
            with mock.patch.object(screens, "LAYOUT_FILE", layout_file.name):
                self.assertEqual(screens.menu_title_region(), [8, 8, 119, 29])


def moved_into(ppm, width, height, right, down):
    """The binary PPM PPM, its left top RIGHT and DOWN into a black picture of WIDTH by HEIGHT, as a binary PPM; what
    of it falls outside is left out."""
    from_width, from_height, pixels = screens.picture(ppm)
    rows = [bytearray(width * screens.BYTES_PER_PIXEL) for _ in range(height)]
    for row in range(min(from_height, height - down)):
        span = min(from_width, width - right) * screens.BYTES_PER_PIXEL
        start = row * from_width * screens.BYTES_PER_PIXEL
        rows[row + down][right * screens.BYTES_PER_PIXEL:right * screens.BYTES_PER_PIXEL + span] = pixels[start:start + span]
    return b"P6\n%d %d\n255\n" % (width, height) + b"".join(bytes(row) for row in rows)


if __name__ == "__main__":
    unittest.main()

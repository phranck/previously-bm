#!/usr/bin/env python3
"""Tests of screens.py against screenshots recorded on the test Pis.

    python3 tests/pi/screens_test.py

Each recording in screens.RECORDINGS_FOLDER is a screenshot of a test Pi's 1120 by 832
picture (core/screenshot/screenshot.h), compressed with gzip. Only Python's
standard library is needed (docs/adr/0008).
"""

import unittest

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
# The screens.json entries of the Power panel and the Workspace.
POWER_PANEL = "power_panel"
WORKSPACE = "workspace"


class PowerPanelTest(unittest.TestCase):
    """The Power panel is found on every machine type the test Pis run."""

    def test_the_power_panel_is_found_on_every_machine_type(self):
        for name in (MONOCHROME_POWER_PANEL, TURBOCOLOR_POWER_PANEL):
            with self.subTest(recording=name):
                self.assertTrue(screens.shows(recording(name), POWER_PANEL))

    def test_the_power_panel_is_found_wherever_nextstep_places_it(self):
        self.assertTrue(screens.shows(recording(MOVED_POWER_PANEL), POWER_PANEL))

    def test_the_workspace_alone_is_no_power_panel(self):
        self.assertFalse(screens.shows(recording(MONOCHROME_WORKSPACE), POWER_PANEL))


class WorkspaceTest(unittest.TestCase):
    """The Workspace is found on every machine type the test Pis run."""

    def test_the_workspace_is_found_on_every_machine_type(self):
        for name in (MONOCHROME_WORKSPACE, TURBOCOLOR_WORKSPACE):
            with self.subTest(recording=name):
                self.assertTrue(screens.shows(recording(name), WORKSPACE))

    def test_the_power_panel_is_no_workspace(self):
        for name in (MONOCHROME_POWER_PANEL, TURBOCOLOR_POWER_PANEL):
            with self.subTest(recording=name):
                self.assertFalse(screens.shows(recording(name), WORKSPACE))


if __name__ == "__main__":
    unittest.main()

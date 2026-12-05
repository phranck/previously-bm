#!/usr/bin/env python3
"""Tests tests/pi/display_plug.py on the host: what it reads from a state and
from the kernel's log.

    python3 tests/pi/display_plug_test.py
"""

import unittest

import display_plug

# A state with the Workspace shown on HDMI0, a display plugged into it.
ON_HDMI0 = {"kernel": {"hdmi_displays": [0], "picture": {"port": 0, "width": 1024, "height": 600}},
            "previous": {"screen": "workspace"}}
# The same state once the display's cable is out: the picture stays on HDMI0.
PULLED = {"kernel": {"hdmi_displays": [], "picture": {"port": 0, "width": 1024, "height": 600}},
          "previous": {"screen": "workspace"}}
# A state in the firmware's framebuffer, whose port the firmware chooses.
FIRMWARE = {"kernel": {"hdmi_displays": [0], "picture": {"port": None, "width": 1920, "height": 1080}},
            "previous": {"screen": "workspace"}}
# A state of a start without a display, the picture going nowhere.
HEADLESS = {"kernel": {"hdmi_displays": [], "picture": None}, "previous": {"screen": "other"}}
# A cube with its second display, both displays plugged in again, the picture
# kept on HDMI1 and the second display back on HDMI0, as the plan puts them.
CUBE_BACK = {"kernel": {"hdmi_displays": [0, 1],
                        "picture": {"port": 1, "width": 1024, "height": 768, "second": 0}},
             "previous": {"screen": "workspace"}}
# The same with the second display shown on no port, as next5 had it on
# 2026-12-05 (#754).
CUBE_SECOND_LOST = {"kernel": {"hdmi_displays": [0, 1],
                               "picture": {"port": 1, "width": 1024, "height": 768, "second": None}},
                    "previous": {"screen": "workspace"}}
# A cube with only HDMI1 plugged in: the second display has no port to go to.
CUBE_ONE_DISPLAY = {"kernel": {"hdmi_displays": [1],
                               "picture": {"port": 1, "width": 1024, "height": 768, "second": None}},
                    "previous": {"screen": "workspace"}}
# A cube whose second display stays on HDMI0 after its cable is out.
CUBE_SECOND_ON_PULLED = {"kernel": {"hdmi_displays": [1],
                                    "picture": {"port": 1, "width": 1024, "height": 768, "second": 0}},
                         "previous": {"screen": "workspace"}}
# Lines of a kernel's log since its start, two of them about the displays.
LOG = ("00:00:01.00 prvsly: Previously 1.0\n"
       "00:00:02.00 kms: HDMI0, HVS channel 1, 1920x1080\n"
       "00:00:03.00 prvsly: Ethernet up\n"
       "00:00:40.00 kernel: HDMI0: a display went\n")


class StateTest(unittest.TestCase):
    """What display_plug reads from a state."""

    def test_names_the_plugged_ports(self):
        self.assertEqual(display_plug.plugged_ports(ON_HDMI0), [0])
        self.assertEqual(display_plug.plugged_ports({}), [])

    def test_names_the_pictures_port(self):
        self.assertEqual(display_plug.picture_port(ON_HDMI0), 0)
        self.assertIsNone(display_plug.picture_port(FIRMWARE))
        self.assertIsNone(display_plug.picture_port(HEADLESS))

    def test_takes_only_the_workspace_on_a_plugged_port(self):
        self.assertTrue(display_plug.shown_as_planned(ON_HDMI0))
        self.assertFalse(display_plug.shown_as_planned(PULLED))
        self.assertFalse(display_plug.shown_as_planned(FIRMWARE))
        self.assertFalse(display_plug.shown_as_planned(HEADLESS))

    def test_plans_the_second_display_on_the_other_plugged_port(self):
        self.assertEqual(display_plug.planned_second_port(1, [0, 1]), 0)
        self.assertEqual(display_plug.planned_second_port(0, [0, 1]), 1)
        self.assertIsNone(display_plug.planned_second_port(1, [1]))

    def test_takes_a_cube_only_with_its_second_display_where_planned(self):
        self.assertTrue(display_plug.shown_as_planned(CUBE_BACK))
        self.assertFalse(display_plug.shown_as_planned(CUBE_SECOND_LOST))
        self.assertTrue(display_plug.shown_as_planned(CUBE_ONE_DISPLAY))
        self.assertFalse(display_plug.shown_as_planned(CUBE_SECOND_ON_PULLED))

    def test_sees_the_first_pull(self):
        self.assertFalse(display_plug.pulled([0])(ON_HDMI0))
        self.assertTrue(display_plug.pulled([0])(PULLED))


class LogTest(unittest.TestCase):
    """What display_plug keeps of the kernel's log."""

    def test_keeps_the_lines_about_the_displays(self):
        self.assertEqual(display_plug.display_lines(LOG), ["00:00:02.00 kms: HDMI0, HVS channel 1, 1920x1080",
                                                           "00:00:40.00 kernel: HDMI0: a display went"])


if __name__ == "__main__":
    unittest.main()

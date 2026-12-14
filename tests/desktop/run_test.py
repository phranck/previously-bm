#!/usr/bin/env python3
"""Tests of run.py's helpers: a key's script lines, the keys of a menu's
path, the Cockpit's keys to a panel, the size and the white pixels of a
screenshot, the sound frames of the "audio" lines, a line of previous.cfg in
its section, the count of failed checks, the scenarios a run passes, all
run at once with their lines in order, which the coverage gate's
declarations name, and the simulator's build without the outer make's
variables.

    python3 tests/desktop/run_test.py

None of them runs the simulator, so they take no time and need no ROMs.
"""

import contextlib
import io
import os
import re
import subprocess
import threading
import unittest
import unittest.mock

import run
from testloop import USAGE_DOWN  # (tests/pi, on the path run.py gives it: the key the menu's walk presses)

# A screenshot of three pixels: white, black, white.
PPM = b"P6\n3 1\n255\n" + bytes((255, 255, 255, 0, 0, 0, 255, 255, 255))
# How long a scenario of the test of scenarios that run at once waits for
# the other, in seconds: long past the moment a scenario that runs beside it
# takes, so only scenarios run one after the other fail it.
SCENARIO_WAIT_SECONDS = 10


class HelpersTest(unittest.TestCase):
    """run.py's helpers."""

    def test_key(self):
        """A key is pressed at its frame and let go two frames later."""
        self.assertEqual(run.key(run.USAGE_F12, 100), "100 key 69 1\n102 key 69 0\n")

    def test_keys(self):
        """The keys of a path, one after the other."""
        self.assertEqual(run.keys([(USAGE_DOWN, 10), (run.USAGE_RETURN, 20)]),
                         "10 key 81 1\n12 key 81 0\n20 key 40 1\n22 key 40 0\n")

    def test_menu_keys(self):
        """The Cockpit opened with no entry lit, an entry lit and its panel
        opened, its keys pressed and the menu closed, each key a menu's step
        after the one before."""
        step = run.MENU_KEY_FRAMES
        # Desktop shows Info, Administration, then Disks. Cooling and eMMC-Memory are hidden.
        self.assertEqual(run.menu_keys(100, run.ENTRY_DISKS, [run.USAGE_TAB]),
                         run.keys([(run.USAGE_F12, 100), (USAGE_DOWN, 100 + step), (USAGE_DOWN, 100 + 2 * step),
                                   (USAGE_DOWN, 100 + 3 * step), (run.USAGE_RETURN, 100 + 4 * step),
                                   (run.USAGE_TAB, 100 + 5 * step), (run.USAGE_F12, 100 + 6 * step)]))
        self.assertEqual(run.menu_keys(100, 0, [], close=False),
                         run.keys([(run.USAGE_F12, 100), (USAGE_DOWN, 100 + step), (run.USAGE_RETURN, 100 + 2 * step)]))

    def test_picture_size(self):
        """A screenshot's size line, and none for one cut off before it."""
        self.assertEqual(run.picture_size(PPM), b"3 1")
        self.assertEqual(run.picture_size(b"P6"), b"")

    def test_white_pixels(self):
        """Only pixels white in all three channels count."""
        self.assertEqual(run.white_pixels(PPM), 2)

    def test_sound_frames(self):
        """The sound frames of each "audio" line, in order."""
        log = ("[sim] frame 420: audio written 1 frames in 1 writes, queue before write min 0, after write max 0,"
               " underruns 0, changing samples 0, sound 2786 frames\n[log] sound\n"
               "[sim] frame 800: audio written 2 frames in 2 writes, queue before write min 0, after write max 0,"
               " underruns 0, changing samples 0, sound 98786 frames\n")
        self.assertEqual(run.sound_frames(log), [2786, 98786])

    def test_section_line(self):
        """A key two sections have is found in the section asked for only."""
        config = "[HardDisk]\nbDiskInserted0 = TRUE\n[MO]\nbDiskInserted0 = FALSE\n"

        def found(section, line):
            return re.search(run.section_line(section, line), config, re.MULTILINE) is not None

        self.assertTrue(found("HardDisk", "bDiskInserted0 = TRUE"))
        self.assertFalse(found("HardDisk", "bDiskInserted0 = FALSE"))
        self.assertTrue(found("MO", "bDiskInserted0 = FALSE"))

    def test_results(self):
        """A failed check is counted and reported, a passed one only reported."""
        results = run.Results()
        with contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertTrue(results.check(True, "boot", "fine"))
            self.assertFalse(results.check(False, "boot", "broken"))
        self.assertEqual(results.failed, 1)
        self.assertIn("PASS  boot: fine", output.getvalue())
        self.assertIn("FAIL  boot: broken", output.getvalue())

    def test_a_scenario_passes_only_where_each_of_its_checks_held(self):
        """Every scenario runs, and only those without a failed check are
        passed, though one before them failed; the failed check is counted."""
        ran = []

        def scenario(name, holds):
            """A scenario NAME whose one check holds where HOLDS is true."""
            return name, lambda simulator, results: ran.append(name) or results.check(holds, name, "a check")

        results = run.Results()
        with contextlib.redirect_stdout(io.StringIO()):
            passed = run.run_scenarios(None, results, [scenario("first", True), scenario("second", False),
                                                       scenario("third", True)])
        self.assertEqual(sorted(ran), ["first", "second", "third"])
        self.assertEqual(passed, ["first", "third"])
        self.assertEqual(results.failed, 1)

    def test_scenarios_run_at_once_and_say_their_lines_in_order(self):
        """The first scenario waits until the second has run, which only
        scenarios that run at once get past, and its lines still come first,
        each scenario's together."""
        second_ran = threading.Event()

        def first(simulator, results):
            """Says a line, waits for the second, and checks it ran."""
            results.say("first begins")
            results.check(second_ran.wait(timeout=SCENARIO_WAIT_SECONDS), "first", "the second ran meanwhile")

        def second(simulator, results):
            """Says a line and lets the first go on."""
            results.say("second")
            second_ran.set()

        with contextlib.redirect_stdout(io.StringIO()) as output:
            passed = run.run_scenarios(None, run.Results(), [("first", first), ("second", second)])
        self.assertEqual(passed, ["first", "second"])
        self.assertEqual(output.getvalue().splitlines(),
                         ["first begins", "PASS  first: the second ran meanwhile", "second"])

    def test_the_simulator_is_built_without_the_outer_makes_variables(self):
        """make test runs run.py, whose make of the simulator would otherwise
        take the outer make's job server from MAKEFLAGS beside its own -j and
        warn that it gives the job server up."""
        made = []

        def make(arguments, **options):
            """Records the variables a make is started with, and prints no program."""
            made.append(options.get("env"))
            return subprocess.CompletedProcess(arguments, 0, stdout="")

        outer = {"MAKEFLAGS": " -j2 --jobserver-auth=fifo:/tmp/outer", "MAKELEVEL": "1"}
        with unittest.mock.patch.dict(os.environ, outer), unittest.mock.patch.object(run.subprocess, "run", make):
            run.Simulator("1", "/tmp")
        self.assertEqual(len(made), 2)
        for environment in made:
            self.assertIsNotNone(environment)
            self.assertFalse(set(outer) & set(environment), sorted(environment))

    def test_every_scenario_is_one_the_declarations_can_name(self):
        """Each declaration of the simulator names one of its scenarios, so
        none is unproven for a name no run gives."""
        names = {name for name, _ in run.SCENARIOS} | {run.WORKSPACE_SCENARIO}
        declarations = run.evidence.read_declarations().values()
        self.assertEqual({declaration.scenario for declaration in declarations
                          if declaration.test == run.evidence.DESKTOP} - names, set())


if __name__ == "__main__":
    unittest.main()

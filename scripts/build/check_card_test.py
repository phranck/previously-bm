#!/usr/bin/env python3
"""Tests of the card's check as make card runs it: a card whose kernels
were built from uncommitted changes is refused, and so is a card that holds
the NeXT agent of the test Pis or a kernel with a route only the test build
has.

    python3 scripts/build/check_card_test.py

The case runs the Makefile's card-check, the step make card ends with, on a
fixture card in a temporary folder. Nothing of the tree or of build/card is
touched.
"""

import os
import re
import subprocess
import tempfile
import unittest

import check_card
import kernel_build
import make_environment
import version

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# The Makefile's target that checks the card make card staged.
CARD_CHECK_TARGET = "card-check"
# The variable that names the card's folder (PRVSLY_CARD in the Makefile).
CARD_VARIABLE = "PRVSLY_CARD"
# The banner a kernel carries, as kernel_build.BANNER reads it, with the
# release, the commit and Previous's revision. The fixture's revision is
# none that Previous has, since only the commit matters here.
BANNER_FORMAT = "Previously %s (%s, Previous %s)"
FIXTURE_PREVIOUS_REVISION = "r0"
# The test build's routes, and the line there that gives a route its path, by the constant's name: group 1 the path.
TEST_ROUTES_SOURCE = os.path.join("interface", "admin-test", "test_routes.cpp")
ROUTE_PATH_FORMAT = r'constexpr std::string_view %s = "([^"]+)";'


def dirty_commit():
    """This tree's commit as version.commit() gives it, marked as a build of
    uncommitted changes (version.DIRTY_SUFFIX) where it is not yet."""
    commit = version.commit()
    return commit if kernel_build.is_dirty(commit) else commit + version.DIRTY_SUFFIX


class CardCheckTest(unittest.TestCase):
    def test_only_cm4_enables_the_internal_usb_host(self):
        """Both CM4 carriers share the Pi 4 image and the same firmware configuration."""
        with open(os.path.join(ROOT, "card", "config.txt"), encoding="utf-8") as source:
            config = source.read()
        section = "[all]"
        settings = []
        for line in config.splitlines():
            if line.startswith("["):
                section = line
            elif line.startswith(("otg_mode=", "kernel=", "cmdline=")):
                settings.append((section, line))
        self.assertEqual(settings, [("[pi4]", "kernel=previously-pi4.img"), ("[cm4]", "otg_mode=1"),
                                    ("[pi5]", "kernel=previously-pi5.img"), ("[all]", "cmdline=/cmdline.txt")])
        # The updater switches a single line in place within one sector.
        marker = b"#os_prefix=kernel"
        data = config.encode()
        self.assertEqual(data.count(marker), 1)
        self.assertLessEqual(data.index(marker) % 512 + len(marker), 512)

    def test_make_card_refuses_a_kernel_of_uncommitted_changes(self):
        """make card-check refuses each kernel whose banner names a build of
        uncommitted changes, though the tree it checks has the same
        uncommitted changes."""
        banner = BANNER_FORMAT % (version.RELEASE, dirty_commit(), FIXTURE_PREVIOUS_REVISION)
        self.assertIsNotNone(kernel_build.dirty_banner(banner.encode()))
        with tempfile.TemporaryDirectory(prefix="previously-card-") as folder:
            for kernel in check_card.KERNELS:
                with open(os.path.join(folder, kernel), "wb") as image:
                    image.write(banner.encode())
            result = subprocess.run(["make", "--no-print-directory", CARD_CHECK_TARGET, CARD_VARIABLE + "=" + folder],
                                    cwd=ROOT, env=make_environment.without_parent_make(), capture_output=True,
                                    text=True, check=False)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        for kernel in check_card.KERNELS:
            self.assertIn(check_card.DIRTY_KERNEL % kernel, result.stdout.splitlines())

    def test_a_card_with_the_next_agent_on_it_is_refused(self):
        """check() names every file of the card that holds the agent's name, also one that holds it across two of
        the chunks the search reads, and none that does not."""
        with tempfile.TemporaryDirectory(prefix="previously-card-") as folder:
            os.makedirs(os.path.join(folder, "disks"))
            straddling = b"\0" * (check_card.SEARCH_CHUNK_BYTES - 3) + check_card.AGENT_MARKER
            files = {"disks/test.img": straddling, "disks/rc.local": b"/usr/local/bin/" + check_card.AGENT_MARKER,
                     "disks/README.txt": b"Disk images"}
            for name, content in files.items():
                with open(os.path.join(folder, name), "wb") as file:
                    file.write(content)
            problems = check_card.check(folder, False)
        self.assertIn(check_card.AGENT_ON_CARD % "disks/test.img", problems)
        self.assertIn(check_card.AGENT_ON_CARD % "disks/rc.local", problems)
        self.assertNotIn(check_card.AGENT_ON_CARD % "disks/README.txt", problems)

    def test_a_kernel_with_a_test_route_is_refused(self):
        """check() names each kernel that holds one of the test build's routes, by the route, and none that holds
        none of them."""
        banner = BANNER_FORMAT % (version.RELEASE, version.commit(), FIXTURE_PREVIOUS_REVISION)
        for route in check_card.TEST_ONLY_ROUTES:
            contents = {"previously-pi4.img": banner.encode() + b"\0" + route,
                        "previously-pi5.img": banner.encode()}
            with tempfile.TemporaryDirectory(prefix="previously-card-") as folder:
                for kernel, content in contents.items():
                    with open(os.path.join(folder, kernel), "wb") as image:
                        image.write(content)
                problems = check_card.check(folder, False)
            self.assertIn(check_card.TEST_ROUTE_IN_KERNEL % ("previously-pi4.img", route.decode()), problems)
            self.assertFalse([line for line in problems if line.startswith("previously-pi5.img holds")])

    def test_the_routes_are_the_test_builds_own(self):
        """SYSTEM_DIGEST_ROUTE is the path kPathSystemDigest gives the route in the test build's source."""
        with open(os.path.join(ROOT, TEST_ROUTES_SOURCE), encoding="utf-8") as source:
            text = source.read()
        found = re.search(ROUTE_PATH_FORMAT % "kPathSystemDigest", text)
        self.assertIsNotNone(found)
        self.assertEqual(found.group(1).encode(), check_card.SYSTEM_DIGEST_ROUTE)


if __name__ == "__main__":
    unittest.main()

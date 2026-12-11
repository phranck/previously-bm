#!/usr/bin/env python3
"""Tests of install.sh, the one-line install, on a machine of the tests' own: every command the script asks the
machine is a stand-in that records what it was asked and answers from the test's state, so neither the network, nor
Homebrew, nor apt, nor Raspberry Pi Imager is reached. The script runs under /bin/bash where there is one, which on
macOS is the bash 3.2 a one-line install runs under.

    python3 scripts/install/install_test.py
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "build"))

import imager_manifest  # noqa: E402
import release  # noqa: E402

SCRIPT_PATH = os.path.join(HERE, "install.sh")
# The one-line install as the README and the guides give it. install-bm.sh on previous.li fetches the latest
# release's install.sh and runs it.
INSTALL_LINE = "curl -fsSL https://previous.li/install-bm.sh | bash"
with open(SCRIPT_PATH, encoding="utf-8") as script_file:
    SCRIPT = script_file.read()
# The bash a one-line install on macOS runs under, where there is one, and the one on the PATH otherwise.
BASH = "/bin/bash" if os.path.exists("/bin/bash") else shutil.which("bash")
# How long one run of the script may take: `30` seconds.
RUN_SECONDS = 30
# The manifest the stand-in for curl hands out.
MANIFEST = '{"os_list": []}\n'
# The Imager's version the stand-ins give, as its Info.plist and its package write it.
APP_VERSION = "v2.0.12"
PACKAGE_VERSION = "2.0.12-1"
# The line the script ends with on success.
LAST_LINE = "  Choose your Raspberry Pi, then the system you want, then the card."

# Stand-ins for what the script asks the machine, each recording what it was asked in $STATE and answering from
# what the test put there. Each also records what reached its stdin, which must be nothing.
STAND_INS = {
    "uname": 'cat "$STATE/system"\n',
    "curl": 'echo "$*" >> "$STATE/curl"\n'
            'cat > "$STATE/curl-stdin"\n'
            '[ ! -f "$STATE/curl-fails" ] || exit 22\n'
            'while [ $# -gt 0 ]; do\n'
            '  if [ "$1" = -o ]; then shift; cat "$STATE/download" > "$1"; fi\n'
            '  shift\ndone\n',
    # Installs the app into $APPLICATIONS_FOLDER, as the cask does into /Applications.
    "brew": 'echo "$*" >> "$STATE/brew"\n'
            'cat > "$STATE/brew-stdin"\n'
            'if [ -f "$STATE/brew-fails" ]; then echo "Error: Download failed" >&2; exit 1; fi\n'
            'mkdir -p "$APPLICATIONS_FOLDER/Raspberry Pi Imager.app/Contents"\n'
            'echo %s > "$APPLICATIONS_FOLDER/Raspberry Pi Imager.app/Contents/Info.version"\n' % APP_VERSION,
    # Mounts a disk image holding the app at the mount point it is given.
    "hdiutil": 'echo "$*" >> "$STATE/hdiutil"\n'
               'case "$1" in attach)\n'
               '  while [ $# -gt 1 ]; do\n'
               '    if [ "$1" = -mountpoint ]; then\n'
               '      mkdir -p "$2/Raspberry Pi Imager.app/Contents"\n'
               '      echo %s > "$2/Raspberry Pi Imager.app/Contents/Info.version"\n'
               '      echo "$2" > "$STATE/mounted"\n'
               '    fi\n'
               '    shift\n'
               '  done ;;\n'
               'esac\n' % APP_VERSION,
    "ditto": 'echo "$*" >> "$STATE/ditto"\ncp -R "$1" "$2"\n',
    "defaults": 'cat "$2.version" 2> /dev/null\n',
    "open": 'echo "$*" >> "$STATE/open"\ncat > "$STATE/open-stdin"\n',
    "sudo": 'case "$1" in -n) [ -f "$STATE/sudo-asks" ] && exit 1; exit 0 ;; -v) exit 0 ;; esac\nexec env "$@"\n',
    "apt-cache": 'cat "$STATE/apt-policy" 2> /dev/null\n',
    # Installs the Imager's command beside the stand-ins.
    "apt-get": 'echo "$*" >> "$STATE/apt-get"\n'
               'cat > "$STATE/apt-get-stdin"\n'
               'printf \'#!/bin/sh\\necho "$*" >> "$STATE/rpi-imager"\\nsleep 3\\n\' > "$TOOLS/rpi-imager"\n'
               'chmod +x "$TOOLS/rpi-imager"\n'
               'echo %s > "$STATE/package"\n' % PACKAGE_VERSION,
    "dpkg-query": 'cat "$STATE/package" 2> /dev/null\n',
}
# The Imager on Linux: one that stays up, and one that ends at once, as it does without a display.
IMAGER_THAT_RUNS = '#!/bin/sh\necho "$*" >> "$STATE/rpi-imager"\nsleep 3\n'
IMAGER_THAT_ENDS = '#!/bin/sh\necho "$*" >> "$STATE/rpi-imager"\nexit 1\n'
# What apt-cache policy says about the Imager's package where apt has one, and where it has none.
APT_HAS_IMAGER = "rpi-imager:\n  Installed: (none)\n  Candidate: 2.0.12-1\n"
APT_HAS_NO_IMAGER = "rpi-imager:\n  Installed: (none)\n  Candidate: (none)\n"


def constant(name):
    """What install.sh declares `readonly NAME="..."` as."""
    found = re.search(r'^readonly %s="([^"]*)"$' % name, SCRIPT, re.MULTILINE)
    if not found:
        raise AssertionError("install.sh declares no %s" % name)
    return found.group(1)


class Machine(unittest.TestCase):
    """A machine of the test's own: a folder of stand-ins, a state folder, a home and an Applications folder."""

    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        root = self.scratch.name
        self.tools = os.path.join(root, "bin")
        self.state = os.path.join(root, "state")
        self.home = os.path.join(root, "home")
        self.applications = os.path.join(root, "Applications")
        self.temporary = os.path.join(root, "tmp")
        for folder in (self.tools, self.state, self.home, self.applications, self.temporary):
            os.mkdir(folder)
        for name, body in STAND_INS.items():
            self.tool(name, "#!/bin/sh\n" + body)
        self.put("download", MANIFEST)
        self.put("system", "Darwin")
        # The script without its own Applications folder, so it looks in the test's.
        declared = 'readonly APPLICATIONS="%s"' % constant("APPLICATIONS")
        self.script = os.path.join(root, "install.sh")
        with open(self.script, "w", encoding="utf-8") as file:
            file.write(SCRIPT.replace(declared, 'readonly APPLICATIONS="%s"' % self.applications))

    def tearDown(self):
        self.scratch.cleanup()

    def tool(self, name, text):
        """Writes the stand-in NAME with the script TEXT."""
        path = os.path.join(self.tools, name)
        with open(path, "w", encoding="utf-8") as file:
            file.write(text)
        os.chmod(path, 0o755)

    def put(self, name, text):
        """Writes TEXT to the state file NAME."""
        with open(os.path.join(self.state, name), "w", encoding="utf-8") as file:
            file.write(text)

    def recorded(self, name):
        """The lines the stand-in recorded in the state file NAME, none where it recorded nothing."""
        path = os.path.join(self.state, name)
        if not os.path.exists(path):
            return []
        with open(path, encoding="utf-8") as file:
            return file.read().splitlines()

    def install_app(self, folder):
        """Puts an Imager into FOLDER, as an earlier install left it."""
        contents = os.path.join(folder, "Raspberry Pi Imager.app", "Contents")
        os.makedirs(contents)
        with open(os.path.join(contents, "Info.version"), "w", encoding="utf-8") as file:
            file.write(APP_VERSION + "\n")

    def run_script(self, status=0, arguments=(), piped=False, without=()):
        """Runs the script, as a file or, with PIPED, through its stdin as a one-line install does, on this
        machine without the commands WITHOUT. Fails unless it ends with STATUS. Returns its lines."""
        for name in without:
            os.remove(os.path.join(self.tools, name))
        path = "%s:/usr/bin:/bin:/usr/sbin:/sbin" % self.tools
        environment = {"PATH": path, "HOME": self.home, "TMPDIR": self.temporary, "STATE": self.state,
                       "TOOLS": self.tools, "APPLICATIONS_FOLDER": self.applications, "NO_COLOR": "1"}
        if piped:
            with open(self.script, encoding="utf-8") as file:
                given = file.read()
            command = [BASH, "-s", "--"] + list(arguments)
        else:
            given = ""
            command = [BASH, self.script] + list(arguments)
        ran = subprocess.run(command, input=given, capture_output=True, text=True, timeout=RUN_SECONDS,
                             check=False, env=environment)
        self.assertEqual(ran.returncode, status, ran.stdout + ran.stderr)
        return ran.stdout.splitlines()

    def manifest_opened(self, line):
        """The manifest's path in the recorded LINE of open or rpi-imager, checked to hold MANIFEST."""
        path = line.split(" ")[-1]
        self.assertTrue(path.endswith("/" + imager_manifest.MANIFEST_NAME), line)
        with open(path, encoding="utf-8") as file:
            self.assertEqual(file.read(), MANIFEST)
        return path


class ReleaseTest(unittest.TestCase):
    def test_the_script_fetches_the_manifest_the_latest_release_carries(self):
        self.assertEqual(constant("MANIFEST_NAME"), imager_manifest.MANIFEST_NAME)
        self.assertEqual(constant("RELEASE_DOWNLOADS"),
                         "https://github.com/%s/releases/latest/download" % release.REPOSITORY)
        self.assertIn(imager_manifest.MANIFEST_NAME, release.ASSET_NAMES)

    def test_the_line_in_the_script_is_previous_li_and_its_pointer_fetches_the_latest_releases_script(self):
        self.assertIn("#   " + INSTALL_LINE + "\n", SCRIPT)
        self.assertIn("# %s/%s\n" % (constant("RELEASE_DOWNLOADS"), release.INSTALL_SCRIPT_NAME), SCRIPT)
        self.assertEqual(os.path.realpath(release.INSTALL_SCRIPT), os.path.realpath(SCRIPT_PATH))

    def test_nothing_runs_before_the_last_line(self):
        self.assertTrue(SCRIPT.endswith('\nmain "$@"\n'))


class MacTest(Machine):
    def test_an_imager_in_applications_is_opened_with_the_manifest(self):
        self.install_app(self.applications)
        lines = self.run_script()
        self.assertEqual(lines, ["", "  Previously", "  NeXTSTEP on a Raspberry Pi, straight from the card.", "",
                                 "  ✓ Raspberry Pi Imager 2.0.12  already in place",
                                 "  ✓ The list of Previously's systems",
                                 "  ✓ Raspberry Pi Imager is open with Previously's systems", "", LAST_LINE, ""])
        self.assertEqual(self.recorded("curl"), ["-fsSL -o %s %s/%s" % (
            self.manifest_opened(self.recorded("open")[0]), constant("RELEASE_DOWNLOADS"),
            imager_manifest.MANIFEST_NAME)])
        self.assertTrue(self.recorded("open")[0].startswith(
            "-a %s/Raspberry Pi Imager.app " % self.applications))
        self.assertEqual(self.recorded("brew"), [])

    def test_an_imager_in_the_home_folder_is_used(self):
        self.install_app(os.path.join(self.home, "Applications"))
        lines = self.run_script()
        self.assertIn("  ✓ Raspberry Pi Imager 2.0.12  already in place", lines)
        self.assertTrue(self.recorded("open")[0].startswith(
            "-a %s/Applications/Raspberry Pi Imager.app " % self.home))

    def test_homebrew_installs_a_missing_imager(self):
        lines = self.run_script()
        self.assertIn("  ✓ Raspberry Pi Imager 2.0.12, installed with Homebrew", lines)
        self.assertEqual(self.recorded("brew"), ["install --cask " + constant("IMAGER_CASK")])
        self.assertEqual(len(self.recorded("open")), 1)

    def test_without_homebrew_the_disk_image_from_raspberrypi_com_is_installed_and_ejected(self):
        lines = self.run_script(without=["brew"])
        self.assertIn("  ✓ Raspberry Pi Imager 2.0.12, installed from raspberrypi.com", lines)
        self.assertEqual(self.recorded("curl")[0].split(" ")[-1], constant("IMAGER_DMG_URL"))
        self.assertEqual(constant("IMAGER_DMG_URL"), "https://downloads.raspberrypi.com/imager/imager_latest.dmg")
        mounted = self.recorded("mounted")[0]
        self.assertEqual(self.recorded("hdiutil")[-1], "detach %s -quiet" % mounted)
        self.assertFalse(os.path.exists(os.path.dirname(mounted)), "the disk image's folder stays behind")
        self.assertTrue(os.path.isdir(os.path.join(self.applications, "Raspberry Pi Imager.app")))

    def test_a_homebrew_that_fails_ends_the_run_and_names_the_log(self):
        self.put("brew-fails", "")
        lines = self.run_script(status=1)
        self.assertEqual(lines[-2], "  ✗ Homebrew could not install Raspberry Pi Imager.")
        self.assertTrue(lines[-1].startswith("    What the tools said is in %s/" % self.temporary), lines[-1])
        self.assertEqual(self.recorded("open"), [])

    def test_a_manifest_that_does_not_download_ends_the_run(self):
        self.install_app(self.applications)
        self.put("curl-fails", "")
        lines = self.run_script(status=1)
        self.assertIn("  ✗ Could not download %s/%s." % (constant("RELEASE_DOWNLOADS"), imager_manifest.MANIFEST_NAME),
                      lines)
        self.assertEqual(self.recorded("open"), [])

    def test_piped_in_it_runs_to_the_end_and_gives_no_command_input(self):
        lines = self.run_script(piped=True)
        self.assertEqual(lines[-2], LAST_LINE)
        for name in ("brew-stdin", "curl-stdin", "open-stdin"):
            self.assertEqual(self.recorded(name), [], name)

    def test_an_unknown_option_is_refused(self):
        self.assertEqual(self.run_script(status=1, arguments=["--update"]),
                         ["  ✗ Unknown option: --update. Try --help."])


class LinuxTest(Machine):
    def setUp(self):
        super().setUp()
        self.put("system", "Linux")

    def test_an_imager_on_the_path_is_started_with_the_manifest(self):
        self.tool("rpi-imager", IMAGER_THAT_RUNS)
        self.put("package", PACKAGE_VERSION)
        lines = self.run_script()
        self.assertIn("  ✓ Raspberry Pi Imager 2.0.12  already in place", lines)
        self.assertEqual(lines[-2], LAST_LINE)
        started = self.recorded("rpi-imager")[0]
        self.assertTrue(started.startswith("--repo "), started)
        self.manifest_opened(started)
        self.assertEqual(self.recorded("apt-get"), [])

    def test_apt_installs_a_missing_imager(self):
        self.put("apt-policy", APT_HAS_IMAGER)
        lines = self.run_script(piped=True)
        self.assertIn("  ✓ Raspberry Pi Imager 2.0.12, installed with apt", lines)
        self.assertEqual(self.recorded("apt-get"), ["install -y -qq rpi-imager"])
        self.assertEqual(self.recorded("apt-get-stdin"), [])
        self.assertEqual(len(self.recorded("rpi-imager")), 1)

    def test_sudo_is_asked_for_before_the_spinner(self):
        self.put("apt-policy", APT_HAS_IMAGER)
        self.put("sudo-asks", "")
        lines = self.run_script()
        self.assertEqual(lines[4:6], ["  The next step needs sudo.", "  ✓ Raspberry Pi Imager 2.0.12, installed with apt"])

    def test_a_system_without_a_package_is_sent_to_raspberrypi_com(self):
        self.put("apt-policy", APT_HAS_NO_IMAGER)
        lines = self.run_script(status=1)
        self.assertEqual(lines[-2:], ["  ✗ Raspberry Pi Imager is not installed, and this system has no package for it.",
                                      "    %s has it. Run this again once it is installed." % constant("IMAGER_PAGE")])
        self.assertEqual(self.recorded("apt-get"), [])

    def test_an_imager_that_ends_at_once_is_reported(self):
        self.tool("rpi-imager", IMAGER_THAT_ENDS)
        lines = self.run_script(status=1)
        self.assertEqual(lines[-1],
                         "  ✗ Raspberry Pi Imager did not start. It needs a desktop to show its window on.")


class OtherSystemTest(Machine):
    def test_another_system_is_sent_to_raspberrypi_com_with_the_manifest(self):
        self.put("system", "FreeBSD")
        lines = self.run_script(status=1)
        self.assertEqual(lines, ["  ✗ This runs on macOS and Linux, not on FreeBSD.",
                                 "    Raspberry Pi Imager for FreeBSD is at %s" % constant("IMAGER_PAGE"),
                                 "    Open %s/%s with it." % (constant("RELEASE_DOWNLOADS"),
                                                             imager_manifest.MANIFEST_NAME)])


if __name__ == "__main__":
    unittest.main()

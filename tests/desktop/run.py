#!/usr/bin/env python3
"""Runs the desktop simulator (boards/desktop/simulator/) through scripted
tests and checks what they show, log and save.

    PRVSLY_ROMS=FOLDER tests/desktop/run.py

The NeXT's ROMs are not part of Previously: PRVSLY_ROMS is a folder with
yours, searched with its subfolders for 64K and 128K .bin files, such as
Previous's Rev_1.0_v41.BIN, Rev_2.5_v66.BIN and Rev_3.3_v74.BIN. The tests
start each NeXT to its ROM monitor, as there is no disk to start from, and
start the NeXT again many times in one run. Each test runs in its own
folder under build/desktop-tests/, which stands in for the card, with its
log (log.txt) and screenshots (.ppm).

PRVSLY_DISK, if set, is a NeXTSTEP 3.3 disk image that logs in on its own,
not part of Previously either: one more test starts NeXTSTEP from a copy of
it to the Workspace, switches it off as a person does and on again, and
waits for the Workspace once more. Its Ethernet is plugged in, and the test
checks that NeXTSTEP's clock is set to the real date.

Every test runs on the build with AddressSanitizer and
UndefinedBehaviorSanitizer (scripts/build/desktop.mk), unless
PRVSLY_SANITIZE=0. A report from either fails the test it came from.

Each test is a scenario of the coverage gate's declarations
(scripts/gates/coverage_exempt.txt). The scenarios run at once, and each
one's lines are printed together, in their order. A run ends by writing its artifact,
build/evidence/desktop.json (scripts/gates/evidence.py): the commit the
simulator was built from, whether every check held, the scenarios whose
checks all held, and the content of each source declared for the simulator.

Only Python's standard library is needed (docs/adr/0008).
"""

import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tests", "pi"))
sys.path.insert(0, os.path.join(ROOT, "scripts", "gates"))

import evidence  # noqa: E402  (scripts/gates: what a run proves for the coverage gate)
import screens  # noqa: E402  (tests/pi, shared with the Pi's test loop)
from testloop import (  # noqa: E402  (the keys tests/pi presses too, and the Cockpit's entries and Tabs it walks)
    ENTRY_DISKS, ENTRY_KEYBOARD_MOUSE, ENTRY_MACHINE, ENTRY_RESTART_NEXT, ENTRY_SOUND, ENTRY_STARTUP, TABS_TO_NEXT_TONE, USAGE_A, USAGE_ESCAPE,
    USAGE_F10, USAGE_F12, USAGE_RETURN, USAGE_RIGHT, USAGE_SPACE, USAGE_TAB, USAGE_UP, downs_to, keys_to_open)
import version  # noqa: E402,I100  (scripts/build, on the path testloop.py gives it: the commit a build is made from)
import make_environment  # noqa: E402,I100  (scripts/build likewise: a make started without the outer make's variables)

OUT = os.path.join(ROOT, "build", "desktop-tests")
TEST_SECONDS = 120
DISK_TEST_SECONDS = 600
ROM_SIZES = (65536, 131072)

# USB HID usages of the keys only these tests press; the keys tests/pi
# presses too are testloop's (tests/pi/testloop.py).
USAGE_POWER = 0x66  # the Pi 400's Fn+F10: the Pi switches off
USAGE_Y = 0x1C  # the answer to the ROM monitor's "really power down?"
KEY_HELD_FRAMES = 2
MENU_KEY_FRAMES = 10  # from one key the menu is given to the next, as the menu tests press them
# The Tabs from a panel's first control to one of its own, in the order Tab
# walks them (FocusableOf() in interface/f12/menu_input.hpp): in the Keyboard
# & Mouse panel from the keyboard's Layout past Swap Command and Alternate to
# the mouse's speed; in the Machine panel from the shelf of boards past the
# models and NeXTdimension, Choose ROM... and the memory to Ethernet
# Connected; in the Disks panel, for a SCSI target with no disk in it, from
# the list of drives past the kinds and Write Protected to New Blank Disk...,
# as the disabled Eject takes no focus.
TABS_TO_MOUSE_SPEED = 2
TABS_TO_ETHERNET = 5
TABS_TO_NEW_BLANK_DISK = 3
MOUSE_SPEEDS = 5  # the Keyboard & Mouse panel's mouse speeds: the right arrow this often reaches the fastest from any
# The Up presses that take New Blank Disk...'s list from its default, 660 MB
# (kDefaultHardDiskBlank in core/next/next_blanks.hpp), to its first, 105 MB.
UPS_TO_SMALLEST_BLANK = 5
# The Cockpit's and its messages' picture, as a screenshot's size line
# gives it while either is shown: MenuArea() in interface/f12/menu_area.hpp
# for the simulator's display of 1280 by 720 (prvsly_display_size() in
# host/picture.h), the whole scale 1 and the width held to 1120; and the
# NeXT's own screen's.
F12_PICTURE = b"1120 720"
NEXT_PICTURE = b"1120 832"
PPM_SIZE_LINE = 1  # the line of a binary PPM's header that gives its size

# A ROM monitor's window, white, fills much of the screen.
MONITOR_WHITE_PIXELS = 300000
WHITE = (255, 255, 255)
PPM_HEADER_LINES = 3
BYTES_PER_PIXEL = 3

BLANK_DISK_BYTES = 110100480  # the menu's 105 MB hard disk
STUB_DISK_BYTES = 1048576  # a disk image the NeXT is given but never reads: 1 MiB of zeros
TONE_FRAMES = 96000  # two seconds at 48 kHz
TONE_SLACK_FRAMES = 1000
TONE_RATE = "48000"  # the Pi 4 and 5's HDMI
TONE_CHUNK = "1536"  # what the Pi 5's HDMI takes at a time
COLD_STARTS = 10
COLD_START_FRAMES = 600  # from one cold start to the next, past the ROM's test
REQUEST_FRAME = 1200  # a request for the Pi, with the NeXT at its ROM monitor
ANSWER_FRAME = 1260  # y to the ROM monitor, which asks once the request pressed its power key
# From the F12 key that closes the menu after New Blank Disk... to y: the
# menu closes once the 105 MB disk is written, about 100 frames later, and
# the ROM monitor asks then.
BLANK_ANSWER_FRAMES = 200
# What the log says where the Cockpit closes with a setting that needs the
# NeXT started again while it runs, as another machine (HandleRequests() in
# emulator/previous/machine/requests.cpp).
SETTINGS_ASKED_LINE = r"the NeXT is asked to switch itself off, and then it starts again with its new settings"
POWER_DOWN_LINE = r"\[RTC\] Power down!"  # what Previous's RTC logs as the NeXT switches itself off
# previous.cfg's machine after an f12 script line: the NeXTcube (NEXT_CUBE040),
# the machine after the NeXT Computer a new card starts with, and its 2.x ROM
# loaded as the NeXT starts with it.
NEXTCUBE_LINE = r"^nMachineType = 1"
NEXTCUBE_ROM_LINE = r"Loading ROM from .*roms/.*2"
MONITOR_FRAMES = 900  # from a start to the ROM monitor
# The program that puts a system onto a card image, beside the simulator
# (DESKTOP_PROGRAMS in scripts/build/desktop.mk), an archive of the host tests
# that is no system's archive from the mirror, and what the program says to a
# call it refuses (card_system.cpp).
CARD_SYSTEM_PROGRAM = "card-system"
CARD_SYSTEM_ARCHIVE = os.path.join(ROOT, "interface", "admin-setup", "testdata", "small-roms.7z")
CARD_SYSTEM_USAGE = r"usage: card-system ARCHIVE SYSTEM CARD"
CARD_SYSTEM_UNKNOWN = r"no system is called nextstep-0\.0"
CARD_SYSTEM_NOT_THE_ARCHIVE = r"nextstep-3\.3: the archive is not the one the mirror serves"
CARD_SYSTEM_UNREADABLE = r"cannot read .*missing\.7z"
ONE_ASKED_STARTS = 2  # the NeXT's first start, and the one a request asks for while it runs
# What the log says as the Pi restarts at once, without the NeXT
# (kRestartAtOnceLine in emulator/previous/machine/requests.cpp).
RESTART_AT_ONCE_LINE = r"the Pi restarts at once, without the NeXT switching itself off"
# What the log says where a request for the Pi asks the NeXT first, and where
# the NeXT then switches itself off (HandleRequests() in requests.cpp, and
# Previous's RTC).
NEXT_ASKED_LINE = r"the NeXT is asked to switch itself off|" + POWER_DOWN_LINE
HALTING_SYSTEM = "nMachineType = 2\nnCpuLevel = 3\n"  # a NeXTstation given a 68030, which its ROM cannot run: the CPU halts at once
HALTED_START_FRAME = 300  # a start of the NeXT, asked for or a key, with its CPU halted and waiting
HALTED_QUIT_FRAME = 600  # past the start and the CPU's next halt
HALTED_LINE = "the NeXT's CPU halted"  # what the log says each time the CPU halts
HALTED_MENU_QUIT_FRAME = 800  # past a start the menu's settings ask for, the menu closed at frame 370, and the next halt
# What the log says each time no drive holds the disk the NeXT is set to start
# from (kNoStartDiskLine in emulator/previous/machine/front_end.cpp), just
# before the Cockpit's No Start Disk message shows.
NO_START_DISK_LINE = re.compile(r"no drive holds the disk the NeXT is set to start from")
# A NeXT Computer set to start from SCSI Disk with no disk in any target.
NO_START_DISK_SYSTEM = "nMachineType = 0\n[Boot]\nnBootDevice = 1\n"
NO_START_DISK_SHOT_FRAME = 60  # the No Start Disk message, shown before the NeXT's first start
NO_START_DISK_ANSWER_FRAME = 70  # Space on its Start NeXT
# Space on the No Start Disk message that a start from SCSI Disk with no disk
# brings, past the menu that set it (closed at frame 370) and the restart.
HALTED_NO_START_DISK_FRAME = 450
# What the log says at each start of the NeXT, as Previous makes its memory
# again and loads the ROM into it (memory_init() at each cold reset).
START_LINE = re.compile(r"Loading ROM from ")
# What the log says at each start of the NeXT as well, as Previous sets its
# timing up again (Timing_Reset() at each cold reset, in timing.c).
TIMING_RESET_LINE = re.compile(r"\[Timing\] Timing system reset")
ONE_START = (1, 1)  # starts_in() of a log in which the NeXT started once: one ROM load, one timing reset
# What the log says once for each start from a disk image the web UI asks for
# (StartFrom() in emulator/previous/machine/requests.cpp).
START_FROM_LINE = re.compile(r"the NeXT starts again from ")
# What the log says where a change of the boot options needs the NeXT started
# again (Change_DoNeedReset() in Previous's change.c).
BOOT_OPTIONS_RESET_LINE = re.compile(r"boot options reset")
SECOND_START_QUIT_FRAME = 300  # a start run for its settings alone: the NeXT is up, and no more is looked at
SANITIZER_REPORT = re.compile(r"runtime error:|ERROR: AddressSanitizer")
# What the SCSI and magneto-optical DMA channels log, as a warning, at the
# start of a transfer that finds bytes left in the channel's buffer.
RESIDUAL_BYTES_LINE = r"\[DMA\] Channel (SCSI|MO): Starting with \d+ residual bytes"
# The log's line with the time the NeXT starts its clock from, as the host
# has it (UTC), and the lines with which NeXTSTEP sets its RTC; the RTC's
# digits are BCD, so they read as the decimal number.
UNIX_TIME_LINE = re.compile(r"\[Timing\] Unix time: \w+ (\w+) (\d+) ")
RTC_DAY_LINE = re.compile(r"\[RTC\] setting day +to (\d+)")
RTC_MONTH_LINE = re.compile(r"\[RTC\] setting month +to (\d+)")

# NeXTSTEP from PRVSLY_DISK, frame by frame (measured on the simulator, with
# the Ethernet plugged in): not up yet, the Workspace up, the power key,
# Return on the Power panel, switched off, a key to switch it on, starting,
# and the Workspace again.
WORKSPACE_NOT_YET = 3000
WORKSPACE_UP = 6000
POWER_KEY = 6010
POWER_PANEL_RETURN = 6100
SWITCHED_OFF = 7300
SWITCH_ON = 7400
STARTING = 7500
WORKSPACE_AGAIN = 13400
# The Pi's time zone the Workspace test sets, with Apply to NeXTSTEP on, so
# the NeXT's disk gets its localtime pointed at NeXTSTEP's own CET before the
# NeXT starts (ApplyGuestTimeZone() in emulator/previous/machine/guest_zone.cpp).
WORKSPACE_COMMAND_LINE = "timezone=Europe/Berlin timezone_nextstep=1"

# [System] settings as Previous's Configuration_SetSystemDefaults() makes
# them for each machine.
STATION = ("nMachineType = 2\nbTurbo = FALSE\nbColor = FALSE\nnCpuLevel = 4\nnCpuFreq = 25\nn_FPUType = 68040\n"
           "nSCSI = 1\nnRTC = 0\nbADB = FALSE\nbNBIC = FALSE\nbDSPMemoryExpansion = TRUE\n")
TURBO_COLOR = ("nMachineType = 2\nbTurbo = TRUE\nbColor = TRUE\nnCpuLevel = 4\nnCpuFreq = 33\nn_FPUType = 68040\n"
               "nSCSI = 1\nnRTC = 1\nbADB = TRUE\nbNBIC = FALSE\nbDSPMemoryExpansion = TRUE\n")
CUBE_TURBO = ("nMachineType = 1\nbTurbo = TRUE\nbColor = FALSE\nnCpuLevel = 4\nnCpuFreq = 33\nn_FPUType = 68040\n"
              "nSCSI = 1\nnRTC = 1\nbADB = TRUE\nbNBIC = TRUE\nbDSPMemoryExpansion = TRUE\n")

# The frame run_edited() changes the card at, past the NeXT's start and the
# save it makes: the simulator runs an audio line there and then waits for
# the script.
EDIT_FRAME = 300
# What the simulator says, unbuffered, once it has run that line.
EDIT_FRAME_LINE = r"\[sim\] frame %d: audio written" % EDIT_FRAME
POLL_SECONDS = 0.1  # how often run_edited() looks at the log
# The [System] keys and values another writer gives a card that holds
# CUBE_TURBO, as the admin's POST /api/machine writes them (ApplySettled() in
# interface/admin-machine/previous_config.cpp): a NeXTstation's.
WRITTEN_MEANWHILE = (("nMachineType", "2"), ("nCpuFreq", "25"))
# What another writer gives the same card at its next start, which saves
# nothing itself, so Previous's first save of that run is the one that keeps
# them: a NeXT Computer at the Nitro's clock, values the card held neither
# before nor after WRITTEN_MEANWHILE.
WRITTEN_AT_NEXT_START = (("nMachineType", "0"), ("nCpuFreq", "40"))


def key(usage, frame):
    """A script's lines that press the key USAGE at FRAME and let it go
    KEY_HELD_FRAMES later."""
    return "%d key %d 1\n%d key %d 0\n" % (frame, usage, frame + KEY_HELD_FRAMES, usage)


def keys(usages_and_frames):
    """key() for each (usage, frame) in USAGES_AND_FRAMES."""
    return "".join(key(usage, frame) for usage, frame in usages_and_frames)


def menu_keys(frame, entry, panel_keys, close=True):
    """The keys, from FRAME on and MENU_KEY_FRAMES apart, that open the
    Cockpit, which a run's first F12 opens with no entry lit, go down to its
    entry ENTRY (testloop's ENTRY_DISKS and the like) and open it with Return
    (keys_to_open()), press each usage of PANEL_KEYS in turn, and close the
    menu with F12, or leave it open where CLOSE is False."""
    usages = [USAGE_F12] + keys_to_open(entry) + list(panel_keys) + ([USAGE_F12] if close else [])
    return keys([(usage, frame + MENU_KEY_FRAMES * step) for step, usage in enumerate(usages)])


def picture_size(ppm):
    """The size line of the binary PPM PPM, as b"1120 832"; b"" where PPM is
    empty or cut off before it."""
    lines = ppm.split(b"\n", PPM_HEADER_LINES)
    return lines[PPM_SIZE_LINE] if len(lines) > PPM_SIZE_LINE else b""


def boot_from_scsi_keys(frame):
    """The keys, from FRAME on, that open the Cockpit's Startup panel, choose
    SCSI Disk in its Start From (the right arrow from ROM Monitor), and close
    the menu again one menu step after the right arrow."""
    return menu_keys(frame, ENTRY_STARTUP, [USAGE_RIGHT])


def between_halts(log):
    """The part of LOG from the CPU's first halt to its second; None where it
    did not halt twice."""
    waits = log.split(HALTED_LINE)
    return waits[1] if len(waits) >= 3 else None


def starts_in(log):
    """How often LOG says the NeXT started, as a pair: its ROM loads
    (START_LINE) and its timing resets (TIMING_RESET_LINE); (0, 0) for None."""
    return (len(START_LINE.findall(log)), len(TIMING_RESET_LINE.findall(log))) if log is not None else (0, 0)


def white_pixels(ppm):
    """How many pixels of the binary PPM PPM are white: none where PPM is
    empty or cut off before its pixels, as a screenshot never taken is."""
    parts = ppm.split(b"\n", PPM_HEADER_LINES)
    if len(parts) <= PPM_HEADER_LINES:
        return 0
    pixels = parts[PPM_HEADER_LINES]
    channels = (pixels[0::BYTES_PER_PIXEL], pixels[1::BYTES_PER_PIXEL], pixels[2::BYTES_PER_PIXEL])
    return sum(1 for pixel in zip(*channels) if pixel == WHITE)


def section_line(section, line):
    """The pattern (for Run.configured) of the line LINE in the section
    SECTION of previous.cfg, whose sections repeat key names such as
    bDiskInserted0."""
    return r"^\[%s\]$(?:\n(?!\[).*)*?\n%s$" % (re.escape(section), re.escape(line))


def in_order(log, patterns):
    """True if LOG has a match for each of PATTERNS, each after the one
    before."""
    position = 0
    for pattern in patterns:
        match = re.compile(pattern).search(log, position)
        if match is None:
            return False
        position = match.end()
    return True


def host_date(log):
    """The (month, day) of the last time the NeXT's clock was started from the
    host's, from LOG; None if it never was."""
    starts = UNIX_TIME_LINE.findall(log)
    return (time.strptime(starts[-1][0], "%b").tm_mon, int(starts[-1][1])) if starts else None


def rtc_date(log):
    """The (month, day) NeXTSTEP last set its RTC to, from LOG; None if it
    never did."""
    months = RTC_MONTH_LINE.findall(log)
    days = RTC_DAY_LINE.findall(log)
    return (int(months[-1]), int(days[-1])) if months and days else None


def sound_frames(log):
    """The frames with sound that each "audio" line of LOG reports."""
    return [int(frames) for frames in re.findall(r"audio written .*, sound (\d+) frames", log)]


class Results:
    """The checks' results and what a scenario says between them: printed as
    they come, or kept in LINES, a list, where one is given, for a scenario
    that runs beside others (run_scenarios())."""

    def __init__(self, lines=None):
        self.failed = 0
        self.lines = lines

    def say(self, text):
        """Prints TEXT, a line, or keeps it in the lines."""
        if self.lines is None:
            print(text)
        else:
            self.lines.append(text)

    def check(self, ok, test, what):
        """Reports one check of TEST: WHAT held if OK."""
        if ok:
            self.say("PASS  %s: %s" % (test, what))
        else:
            self.say("FAIL  %s: %s (see %s)" % (test, what, os.path.relpath(os.path.join(OUT, test), ROOT)))
            self.failed += 1
        return ok


class Run:
    """What one test left: its folder, its log, its files."""

    def __init__(self, name):
        self.name = name
        self.folder = os.path.join(OUT, name)

    def path(self, name):
        """The path of a file in the test's folder."""
        return os.path.join(self.folder, name)

    def log(self):
        """The test's log, the simulator's standard output and error."""
        return self.read("log.txt").decode("utf-8", "replace")

    def read(self, name):
        """A file of the test's folder, or b"" if it isn't there."""
        try:
            with open(self.path(name), "rb") as file:
                return file.read()
        except OSError:
            return b""

    def logged(self, pattern):
        """True if the log has a line PATTERN matches."""
        return re.search(pattern, self.log()) is not None

    def configured(self, file, pattern):
        """True if FILE in the test's folder has a line PATTERN matches."""
        return re.search(pattern, self.read(file).decode("utf-8", "replace"), re.MULTILINE) is not None


class Simulator:
    """Runs the desktop simulator, each test in a folder that stands in for
    the card."""

    def __init__(self, sanitize, roms):
        self.sanitize = sanitize
        self.roms = roms
        desktop = ["make", "-s", "-C", ROOT, "-f", "scripts/build/desktop.mk", "PRVSLY_SANITIZE=" + sanitize]
        # make test runs this script, whose own make then takes neither the
        # outer make's job server nor its variables.
        environment = make_environment.without_parent_make()
        subprocess.run(desktop + ["-j%d" % (os.cpu_count() or 2)], check=True, env=environment)
        program = subprocess.run(desktop + ["print-program"], check=True, capture_output=True, text=True,
                                 env=environment).stdout.strip()
        self.program = os.path.join(ROOT, program)

    def run(self, name, script, system=None, command_line="", environment=None, with_roms=True, seconds=TEST_SECONDS,
            edit=None):
        """Runs SCRIPT in the folder for test NAME, with the ROMs unless
        WITH_ROMS is False, previous.cfg's [System] section SYSTEM, and the
        settings COMMAND_LINE; at most SECONDS. EDIT, a function of the run,
        changes the card at EDIT_FRAME, before SCRIPT, whose lines then come
        after that frame (run_edited()); None, the default, for none. A
        folder a run left stays the card of the next run
        of the same NAME, whose log replaces the first's."""
        run = Run(name)
        os.makedirs(run.folder, exist_ok=True)
        if with_roms and not os.path.islink(run.path("roms")):
            os.symlink(self.roms, run.path("roms"))
        if system is not None:
            with open(run.path("previous.cfg"), "w", encoding="utf-8") as config:
                config.write("[System]\n" + system)
        env = dict(os.environ, PRVSLY_CMDLINE=("root=. " + command_line).strip(), **(environment or {}))
        with open(run.path("log.txt"), "wb") as log:
            output = {"stdout": log, "stderr": subprocess.STDOUT, "cwd": run.folder, "env": env}
            try:
                if edit is None:
                    subprocess.run([self.program], input=script.encode(), timeout=seconds, check=False, **output)
                else:
                    self.run_edited(run, script, edit, seconds, output)
            except subprocess.TimeoutExpired:
                log.write(b"\n[test] stopped after %d s\n" % seconds)
        return run

    def run_edited(self, run, script, edit, seconds, output):
        """Runs the simulator for RUN with OUTPUT, Popen's output arguments,
        to EDIT_FRAME alone, then EDIT(RUN) while it waits there for its next
        line (EDIT_FRAME_LINE), then SCRIPT. The simulator reads a line only
        once the one before has run, so nothing of SCRIPT runs before EDIT.
        Raises TimeoutExpired after SECONDS."""
        deadline = time.monotonic() + seconds
        with subprocess.Popen([self.program], stdin=subprocess.PIPE, **output) as process:
            try:
                process.stdin.write(b"%d audio\n" % EDIT_FRAME)
                process.stdin.flush()
                while not run.logged(EDIT_FRAME_LINE):
                    if process.poll() is not None:
                        return
                    if time.monotonic() > deadline:
                        raise subprocess.TimeoutExpired(self.program, seconds)
                    time.sleep(POLL_SECONDS)
                edit(run)
                process.stdin.write(script.encode())
                process.stdin.close()
                process.wait(timeout=max(0.0, deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                process.kill()
                raise


def stub_disk(name):
    """Makes the folder for test NAME, writes a disk image of
    STUB_DISK_BYTES zeros into it as disk.img, and returns its path."""
    os.makedirs(Run(name).folder)
    image = Run(name).path("disk.img")
    with open(image, "wb") as file:
        file.write(bytes(STUB_DISK_BYTES))
    return image


def collect_roms(folder, into):
    """Copies the NeXT ROMs in FOLDER and its subfolders into INTO."""
    os.makedirs(into)
    for directory, _, names in os.walk(folder):
        for name in names:
            path = os.path.join(directory, name)
            if name.lower().endswith(".bin") and os.path.getsize(path) in ROM_SIZES:
                shutil.copy(path, into)


def test_machines(simulator, results):
    """The NeXT Computer (68030), the NeXTstation (68040, ROM 2.x) and the
    NeXTstation Turbo Color (ROM 3.x) start to their ROM monitors."""
    results.say("The NeXT Computer (68030) starts to its ROM monitor")
    boot = simulator.run("boot", "900 shot a.ppm\n1800 shot b.ppm\n1801 quit\n")
    results.check(boot.logged(r"Loading ROM from .*roms/"), "boot", "a ROM found in roms/")
    results.check(boot.logged(r"CPU=68030, FPU=68882, MMU=68030"), "boot", "a 68030 with its FPU and MMU")
    results.check(boot.configured("previous.cfg", r"^szRom030FileName = .*roms/"), "boot",
                  "a new card's previous.cfg names the ROM")
    results.check(boot.configured("previous.cfg", r"^bEthernetConnected = TRUE"), "boot",
                  "a new card's NeXT has its Ethernet plugged in")
    results.check(boot.configured("previous.cfg", section_line("Boot", "bVerbose = FALSE")), "boot",
                  "a new card's NeXT starts without its ROM monitor's window")
    results.check(white_pixels(boot.read("b.ppm")) > MONITOR_WHITE_PIXELS, "boot", "the ROM monitor's window")
    results.check(boot.read("a.ppm") != b"" and boot.read("a.ppm") == boot.read("b.ppm"), "boot", "a and b are the same")
    # The same card again: the start changes nothing in previous.cfg, which it
    # leaves alone (the save replaces the file, so its time would change).
    saved = os.stat(boot.path("previous.cfg")).st_mtime_ns
    boot = simulator.run("boot", "%d quit\n" % SECOND_START_QUIT_FRAME)
    results.check(boot.logged(r"Loading ROM from .*roms/") and os.stat(boot.path("previous.cfg")).st_mtime_ns == saved,
                  "boot", "a second start leaves previous.cfg alone")

    results.say("The NeXTstation (68040, ROM 2.x) and NeXTstation Turbo Color (ROM 3.x)")
    station = simulator.run("station", "1800 shot a.ppm\n1801 quit\n", STATION)
    results.check(station.logged(r"CPU=68040, FPU=68040, MMU=68040"), "station", "a 68040")
    results.check(station.logged(r"Loading ROM from .*roms/.*2"), "station", "the 2.x ROM")
    # previous.cfg was there (its [System]): saving it goes through a
    # temporary file, which is in memory (emulator/previous/host/temporary_file.cpp).
    results.check(station.configured("previous.cfg", r"^\[Dimension\]"), "station",
                  "settings saved over an existing previous.cfg")
    results.check(station.configured("previous.cfg", r"^szRom040FileName = .*roms/"), "station",
                  "the ROM saved over an existing previous.cfg")
    results.check(station.configured("previous.cfg", section_line("Boot", "bVerbose = TRUE")), "station",
                  "a card that has previous.cfg keeps the ROM monitor's window it starts with")
    results.check(white_pixels(station.read("a.ppm")) > MONITOR_WHITE_PIXELS, "station", "the ROM monitor's window")
    turbo_color = simulator.run("turbocolor", "1800 shot a.ppm\n1801 quit\n", TURBO_COLOR)
    results.check(turbo_color.logged(r"Loading ROM from .*roms/.*3"), "turbocolor", "the 3.x ROM")
    results.check(white_pixels(turbo_color.read("a.ppm")) > MONITOR_WHITE_PIXELS, "turbocolor",
                  "the ROM monitor's window")


def test_missing_disk(simulator, results):
    """A disk image previous.cfg names that is not there: the drive is left
    empty, and the start saves that in previous.cfg, though it changes nothing
    else in it. The first start of the card has the image and saves the file;
    the second has not."""
    results.say("A disk image that is not there is left out of previous.cfg")
    name = "missingdisk"
    image = stub_disk(name)
    rom = next(entry for entry in sorted(os.listdir(simulator.roms))
               if os.path.getsize(os.path.join(simulator.roms, entry)) == ROM_SIZES[0])
    system = ("nMachineType = 0\n[ROM]\nszRom030FileName = %s\n[HardDisk]\nszImageName0 = %s\nnDeviceType0 = 1\n"
              "bDiskInserted0 = TRUE\n" % (os.path.join(simulator.roms, rom), image))
    first = simulator.run(name, "%d quit\n" % SECOND_START_QUIT_FRAME, system)
    results.check(first.configured("previous.cfg", section_line("HardDisk", "bDiskInserted0 = TRUE")), name,
                  "the disk is in the first start's file")
    os.remove(image)
    second = simulator.run(name, "%d quit\n" % SECOND_START_QUIT_FRAME)
    results.check(second.logged(r"SCSI disk 0: .*disk\.img is not there"), name, "the log says the image is not there")
    results.check(second.configured("previous.cfg", section_line("HardDisk", "bDiskInserted0 = FALSE")), name,
                  "previous.cfg saved with the drive empty")


def test_written_meanwhile(simulator, results):
    """previous.cfg changed by another writer while the NeXT runs, as the
    admin's POST /api/machine changes it: Previous's next save, here the one
    for a start from a disk image, keeps what the other writer wrote and
    writes what Previous changed itself. The same card started again saves
    nothing at its start, so the first save of that run keeps a machine
    written then."""
    results.say("A machine written into previous.cfg while the NeXT runs stays there through Previous's next save")
    name = "writtenmeanwhile"
    image = stub_disk(name)
    script = "%d run %s\n%d quit\n" % (REQUEST_FRAME, image, REQUEST_FRAME + MONITOR_FRAMES)

    def writer(keys):
        """An edit for Simulator.run() that gives each (key, value) of KEYS
        its value in the card's previous.cfg, in the line the key stands in."""
        def write(run):
            with open(run.path("previous.cfg"), encoding="utf-8") as config:
                text = config.read()
            for key_name, value in keys:
                text = re.sub(r"^%s = .*$" % re.escape(key_name), "%s = %s" % (key_name, value), text, count=1,
                              flags=re.MULTILINE)
            with open(run.path("previous.cfg"), "w", encoding="utf-8") as config:
                config.write(text)
        return write

    for keys_written, system, what in ((WRITTEN_MEANWHILE, CUBE_TURBO, "a new card"),
                                       (WRITTEN_AT_NEXT_START, None, "the card started again")):
        run = simulator.run(name, script, system, edit=writer(keys_written))
        results.check(run.logged(START_FROM_LINE), name, "%s: Previous saves previous.cfg for the start from the disk image" % what)
        for key_name, value in keys_written:
            written = "%s = %s" % (key_name, value)
            results.check(run.configured("previous.cfg", section_line("System", written)), name,
                          "%s: the other writer's %s is still in previous.cfg" % (what, written))
        results.check(run.configured("previous.cfg", section_line("HardDisk", "bDiskInserted0 = TRUE")), name,
                      "%s: Previous's own change, the disk inserted, is in previous.cfg" % what)
    results.check(sorted(os.listdir(Run(name).folder)) == ["disk.img", "log.txt", "previous.cfg", "roms"], name,
                  "no file of Previous's settings is left beside previous.cfg")


def test_refresh_rate(simulator, results):
    """A refresh rate of 0 or below keeps the default, 60 Hz: the clock
    divides by it."""
    results.say("A refresh rate of 0 or below keeps 60 Hz")
    for rate in ("0", "-60"):
        name = "refresh" + rate
        run = simulator.run(name, "900 shot a.ppm\n901 quit\n", environment={"PRVSLY_SIM_REFRESH": rate})
        results.check(white_pixels(run.read("a.ppm")) > MONITOR_WHITE_PIXELS, name, "the ROM monitor's window")


def test_keyboard(simulator, results):
    """Typing at the ROM monitor, slowly and fast, on either keyboard."""
    results.say("Typing at the ROM monitor")
    typing = simulator.run("typing", "1200 shot before.ppm\n1210 type help\n" + key(USAGE_RETURN, 1260) +
                           "1500 shot after.ppm\n1501 quit\n")
    results.check(typing.read("before.ppm") != typing.read("after.ppm"), "typing", "before and after differ")
    # The same keys, each pressed and let go in the same frame as the others
    # (fast typing, a key let go as the next is pressed): the NeXT's
    # keyboard holds one event at a time, so they must reach it one by one.
    fast = "".join("1210 key %d 1\n1210 key %d 0\n" % (usage, usage) for usage in (0x0B, 0x08, 0x0F, 0x13, USAGE_RETURN))
    fast_typing = simulator.run("fasttype", fast + "1500 shot after.ppm\n1501 quit\n")
    results.check(fast_typing.read("after.ppm") == typing.read("after.ppm"), "fasttype",
                  "keys in one frame type what keys one by one do")
    # The Turbos' keyboard is Apple's (ADB): A is its key code 0, which the
    # key table also had for "no key".
    adb = simulator.run("adbkeys", "1800 shot before.ppm\n" + key(USAGE_A, 1810) + "1900 shot after.ppm\n1901 quit\n",
                        TURBO_COLOR)
    results.check(adb.read("before.ppm") != adb.read("after.ppm"), "adbkeys", "A types on the Turbos' keyboard")


def test_menu(simulator, results):
    """The Cockpit, and the settings it saves."""
    results.say("The Cockpit")
    menu = simulator.run("menu", "1200 shot before.ppm\n" + key(USAGE_F12, 1210) + "1230 shot menu.ppm\n" +
                         key(USAGE_ESCAPE, 1240) + "1260 shot after.ppm\n1261 quit\n")
    results.check(screens.shows(menu.read("menu.ppm"), "f12_menu") and picture_size(menu.read("menu.ppm")) == F12_PICTURE,
                  "menu", "F12 shows the Cockpit in its picture of 1120 by 720, the simulator's display at a whole scale")
    results.check(menu.read("before.ppm") == menu.read("after.ppm"), "menu", "Escape takes it away again")
    # Restart NeXT, which asks first: Tab to its Restart, and Space presses it.
    restart = simulator.run("menurestart", menu_keys(REQUEST_FRAME, ENTRY_RESTART_NEXT, [USAGE_TAB, USAGE_SPACE], close=False) +
                            "%d quit\n" % (REQUEST_FRAME + MONITOR_FRAMES))
    results.check(restart.logged(r"the NeXT starts again, as asked") and
                  len(START_LINE.findall(restart.log())) == ONE_ASKED_STARTS, "menurestart",
                  "the menu's Restart NeXT asks for a start, and the NeXT starts once for it")

    results.say("The Cockpit's settings")
    # The Keyboard & Mouse panel's mouse speed, the right arrow to its last: Fastest.
    mouse = simulator.run("mouse", menu_keys(600, ENTRY_KEYBOARD_MOUSE, [USAGE_TAB] * TABS_TO_MOUSE_SPEED +
                                             [USAGE_RIGHT] * MOUSE_SPEEDS) + "800 quit\n")
    results.check(mouse.configured("previous.cfg", r"^fLinScale = 2"), "mouse",
                  "the Keyboard & Mouse panel's mouse speed saved in previous.cfg")
    # The Startup panel's Start From: SCSI Disk.
    boot_menu = simulator.run("boot_menu", boot_from_scsi_keys(600) + "800 quit\n")
    results.check(boot_menu.configured("previous.cfg", r"^nBootDevice = 1"), "boot_menu",
                  "the Startup panel's Start From saved in previous.cfg")
    results.check(boot_menu.logged(BOOT_OPTIONS_RESET_LINE), "boot_menu", "the NeXT restarts for it")
    # The Machine panel's Ethernet Connected, which Space turns over: the
    # NeXT's network, which a new card has plugged in, out.
    ethernet = simulator.run("ethernet", menu_keys(600, ENTRY_MACHINE, [USAGE_TAB] * TABS_TO_ETHERNET + [USAGE_SPACE]) +
                             "1200 quit\n")
    results.check(ethernet.configured("previous.cfg", r"^bEthernetConnected = FALSE"), "ethernet",
                  "the Machine panel's Ethernet Connected saved in previous.cfg")
    # The Disks panel's New Blank Disk... for SCSI Disk 0, its list taken up
    # to 105 MB, and Return presses Create. A hard disk waits until the NeXT,
    # at its ROM monitor, has switched itself off, and goes in as it starts
    # again.
    blank_keys = [USAGE_TAB] * TABS_TO_NEW_BLANK_DISK + [USAGE_SPACE] + [USAGE_UP] * UPS_TO_SMALLEST_BLANK + [USAGE_RETURN]
    closed = REQUEST_FRAME + MENU_KEY_FRAMES * (downs_to(ENTRY_DISKS) + len(blank_keys) + 2)
    blank = simulator.run("blank", menu_keys(REQUEST_FRAME, ENTRY_DISKS, blank_keys) +
                          key(USAGE_Y, closed + BLANK_ANSWER_FRAMES) +
                          "%d quit\n" % (closed + BLANK_ANSWER_FRAMES + MONITOR_FRAMES))
    disk = blank.path(os.path.join("disks", "blank105.sd"))
    results.check(os.path.isfile(disk) and os.path.getsize(disk) == BLANK_DISK_BYTES and not any(blank.read(disk)),
                  "blank", "a 105 MB blank disk, all zeros, in disks/")
    results.check(blank.configured("previous.cfg", r"^szImageName0 = .*disks/blank105\.sd"), "blank", "it is SCSI disk 0")
    results.check(in_order(blank.log(), [SETTINGS_ASKED_LINE, POWER_DOWN_LINE, r"SCSI disk 0: Insert .*blank105\.sd"]),
                  "blank", "the NeXT has it once it has switched itself off and started again")


def test_no_start_disk(simulator, results):
    """A NeXT set to start from SCSI Disk while no SCSI target holds a disk:
    the Cockpit's No Start Disk message says so before the NeXT starts, and
    its Start NeXT, which Space presses as the keyboard's ring starts on it,
    starts the NeXT as it is set."""
    results.say("No Start Disk before a NeXT starts from a disk no drive holds")
    name = "nostartdisk"
    run = simulator.run(name, "%d shot message.ppm\n" % NO_START_DISK_SHOT_FRAME + key(USAGE_SPACE, NO_START_DISK_ANSWER_FRAME) +
                        "%d shot started.ppm\n%d quit\n" % (MONITOR_FRAMES, MONITOR_FRAMES + 1), NO_START_DISK_SYSTEM)
    results.check(run.logged(NO_START_DISK_LINE) and picture_size(run.read("message.ppm")) == F12_PICTURE, name,
                  "the log says no drive holds the disk, and the message stands in the menu's picture of 1120 by 720")
    results.check(picture_size(run.read("started.ppm")) == NEXT_PICTURE and len(NO_START_DISK_LINE.findall(run.log())) == 1,
                  name, "Start NeXT starts the NeXT, whose screen shows again, and asks no more")


def test_f12_settings(simulator, results):
    """The Cockpit closed with another machine chosen, which the script's
    f12 line stands in for: a NeXT that runs is never restarted by the new
    machine as it is written. Closed without more, the menu presses the
    NeXT's power key, and the NeXT starts again as the new machine once it
    has switched itself off. Restart Previously and Power Off press it too,
    and the Pi follows, the new machine saved in previous.cfg for the next
    start. Restart NeXT switches the NeXT off and on once, as the new
    machine."""
    results.say("A machine chosen in the Cockpit waits until the NeXT has switched itself off")
    quit_line = "%d quit\n" % (REQUEST_FRAME + MONITOR_FRAMES)
    answer = key(USAGE_Y, ANSWER_FRAME)
    name = "f12close"
    run = simulator.run(name, "%d f12 close\n" % REQUEST_FRAME + answer + quit_line)
    results.check(run.configured("previous.cfg", NEXTCUBE_LINE), name, "the NeXTcube saved in previous.cfg")
    loads = len(START_LINE.findall(run.log()))
    results.check(in_order(run.log(), [SETTINGS_ASKED_LINE, POWER_DOWN_LINE, NEXTCUBE_ROM_LINE]) and
                  loads == ONE_ASKED_STARTS, name,
                  "the NeXT is asked to switch itself off, and starts once, as the NeXTcube, after it has (%d ROM loads)"
                  % loads)
    for name, closing, asked, done in (
            ("f12restartpi", "restart-previously", r"the NeXT is asked to switch itself off, and then the Pi restarts",
             r"the Pi restarts"),
            ("f12poweroff", "power-off", r"the NeXT is asked to switch itself off, and then the Pi switches off",
             r"the Pi switches off")):
        run = simulator.run(name, "%d f12 %s\n" % (REQUEST_FRAME, closing) + answer + quit_line)
        results.check(run.configured("previous.cfg", NEXTCUBE_LINE), name,
                      "the NeXTcube saved in previous.cfg for the next start")
        loads = len(START_LINE.findall(run.log()))
        results.check(in_order(run.log(), [asked, POWER_DOWN_LINE, done]) and loads == 1, name,
                      "the NeXT is asked to switch itself off and not started again, and the Pi follows (%d ROM loads)"
                      % loads)
    name = "f12restartnext"
    run = simulator.run(name, "%d f12 restart-next\n" % REQUEST_FRAME + quit_line)
    results.check(run.configured("previous.cfg", NEXTCUBE_LINE), name, "the NeXTcube saved in previous.cfg")
    loads = len(START_LINE.findall(run.log()))
    results.check(in_order(run.log(), [r"the NeXT starts again, as asked", NEXTCUBE_ROM_LINE]) and
                  loads == ONE_ASKED_STARTS, name,
                  "Restart NeXT switches the NeXT off and on once, as the NeXTcube (%d ROM loads)" % loads)


def test_network(simulator, results):
    """Started from the network: the ROM asks for its address (BOOTP), which
    SLiRP answers, and loads its boot file over TFTP."""
    results.say("The network (SLiRP)")
    netboot = simulator.run("netboot", "3000 shot a.ppm\n3001 quit\n",
                            "nMachineType = 0\n[Boot]\nnBootDevice = 2\n[Ethernet]\nbEthernetConnected = TRUE\n")
    results.check(netboot.logged(r"SLiRP started"), "netboot", "SLiRP starts")
    results.check(netboot.logged(r"network: frame 1 from the NeXT"), "netboot", "the NeXT's packets reach SLiRP")
    results.check(netboot.logged(r"network: frame 1 to the NeXT"), "netboot", "SLiRP's answers reach the NeXT")


def test_halt(simulator, results):
    """A CPU that halts stops, and waits."""
    results.say("A CPU that halts stops, and waits")
    halt = simulator.run("halt", "600 quit\n", HALTING_SYSTEM)
    results.check(halt.logged(r"CPU halted"), "halt", "the CPU halted")
    results.check(len(re.findall(r"CPU halted", halt.log())) <= 2, "halt", "it halted once, and waited")

    results.say("A NeXT that waits, stopped, starts once, whether Return on CPU Halted's Restart NeXT, the web UI or the menu's"
          " Restart NeXT starts it")
    for name, start in (("haltkey", key(USAGE_RETURN, HALTED_START_FRAME)),
                        ("haltrequest", "%d webui coldstart\n" % HALTED_START_FRAME),
                        ("haltmenu", menu_keys(HALTED_START_FRAME, ENTRY_RESTART_NEXT, [USAGE_TAB, USAGE_SPACE], close=False))):
        run = simulator.run(name, start + "%d quit\n" % HALTED_QUIT_FRAME, HALTING_SYSTEM)
        starts = starts_in(between_halts(run.log()))
        results.check(starts == ONE_START, name,
                      "the CPU halted, the NeXT started once, and the CPU halted again (%d ROM loads, %d timing resets)"
                      % starts)

    results.say("A NeXT that waits, stopped, starts once from a disk image the web UI asks for, or for a menu setting that needs it")
    name = "haltstartfrom"
    run = simulator.run(name, "%d run %s\n%d quit\n" % (HALTED_START_FRAME, stub_disk(name), HALTED_QUIT_FRAME),
                        HALTING_SYSTEM)
    wait = between_halts(run.log())
    starts = starts_in(wait)
    results.check(wait is not None and len(START_FROM_LINE.findall(wait)) == 1 and starts == ONE_START, name,
                  "the CPU halted, the NeXT started once from the image, and halted again (%d ROM loads, %d timing resets)"
                  % starts)
    name = "haltsettings"
    run = simulator.run(name, boot_from_scsi_keys(HALTED_START_FRAME) + key(USAGE_SPACE, HALTED_NO_START_DISK_FRAME) +
                        "%d quit\n" % HALTED_MENU_QUIT_FRAME, HALTING_SYSTEM)
    wait = between_halts(run.log())
    starts = starts_in(wait)
    results.check(wait is not None and BOOT_OPTIONS_RESET_LINE.search(wait) is not None and starts == ONE_START, name,
                  "the CPU halted, the menu's Start From and No Start Disk's Start NeXT started the NeXT once, and it "
                  "halted again (%d ROM loads, %d timing resets)" % starts)


def test_sound(simulator, results):
    """The Sound panel's Play NeXT Tone: two seconds at 44.1 kHz, made the
    NeXT's way, must be two seconds at 48 kHz, 96000 frames, neither
    stretched (lower) nor squeezed (higher). With a buffer too small for the
    HDMI's transfers it came out stretched."""
    results.say("Sound at the NeXT's pitch over the Pi 5's HDMI (48 kHz, 32 ms at a time)")
    # Tab past the volume and the output to Play NeXT Tone, and Space plays it
    # while the menu stays open.
    script = (menu_keys(300, ENTRY_SOUND, [USAGE_TAB] * TABS_TO_NEXT_TONE, close=False) +
              "420 audio\n" + key(USAGE_SPACE, 430) + "800 audio\n801 quit\n")
    tone = simulator.run("tone", script, environment={"PRVSLY_SIM_RATE": TONE_RATE, "PRVSLY_SIM_CHUNK": TONE_CHUNK})
    results.check(tone.logged(r"test tone, 440 Hz at 44100 Hz .the NeXT's way."), "tone", "the tone played the NeXT's way")
    frames = sound_frames(tone.log())
    played = frames[1] - frames[0] if len(frames) == 2 else None
    results.check(played is not None and abs(played - TONE_FRAMES) <= TONE_SLACK_FRAMES, "tone",
                  "2 s of it is 2 s at 48 kHz (%s frames)" % played)


def test_requests(simulator, results):
    """No ROM; the web UI's requests; the power key; and the NeXT started
    again many times in one run. A request for the Pi presses the NeXT's
    power key, the ROM monitor asks itself, and the Pi follows only once the
    NeXT has switched itself off; the admin's restart at once never asks the
    NeXT."""
    results.say("No ROM")
    norom = simulator.run("norom", "120 quit\n", with_roms=False)
    # The desktop's Previous names its own data folder's ROM, so the stop names that path (MissingRomReason()).
    results.check(norom.logged(r"Previous stops: The NeXT Computer's ROM \S+Rev_1\.0_v41\.BIN is not on the card\."), "norom",
                  "says which ROM is not on the card")

    results.say("Web UI requests")
    reboot = simulator.run("reboot", "%d webui reboot\n" % REQUEST_FRAME + key(USAGE_Y, ANSWER_FRAME) + "1400 quit\n")
    results.check(in_order(reboot.log(), [r"the NeXT is asked to switch itself off, and then the Pi restarts",
                                          POWER_DOWN_LINE, r"the Pi restarts"]), "reboot",
                  "asks the NeXT, and restarts once it has switched itself off")
    # The admin's POST /api/pi/reboot, with the NeXT at its ROM monitor, which is never asked and never answered.
    at_once = simulator.run("rebootatonce", "%d webui reboot-at-once\n%d quit\n" % (REQUEST_FRAME,
                                                                                     REQUEST_FRAME + MONITOR_FRAMES))
    results.check(in_order(at_once.log(), [RESTART_AT_ONCE_LINE, r"the Pi restarts", r"\[sim\] reboot requested"]) and
                  not at_once.logged(NEXT_ASKED_LINE), "rebootatonce",
                  "restarts at once, without asking the NeXT to switch itself off")
    cold_start = simulator.run("coldstart", "1200 webui coldstart\n1260 quit\n")
    results.check(cold_start.logged(r"the NeXT starts again, as asked"), "coldstart", "restarts the NeXT")
    name = "startfrom"
    start_from = simulator.run(name, "%d run %s\n%d quit\n" % (REQUEST_FRAME, stub_disk(name),
                                                                REQUEST_FRAME + MONITOR_FRAMES))
    results.check(len(START_FROM_LINE.findall(start_from.log())) == 1 and
                  len(START_LINE.findall(start_from.log())) == ONE_ASKED_STARTS, name,
                  "a start from a disk image while the NeXT runs starts it once")

    results.say("The power key (Pi 400: Fn+F10) shuts down")
    power = simulator.run("powerkey", key(USAGE_POWER, REQUEST_FRAME) + key(USAGE_Y, ANSWER_FRAME) + "1400 quit\n")
    results.check(in_order(power.log(), [r"the NeXT is asked to switch itself off, and then the Pi switches off",
                                         POWER_DOWN_LINE, r"the Pi switches off"]), "powerkey",
                  "the power key asks the NeXT, and powers off once it has switched itself off")

    results.say("The NeXT started again %d times in one run" % COLD_STARTS)
    # Previous frees and allocates the NeXT's memory each time.
    starts = [MONITOR_FRAMES + COLD_START_FRAMES * start for start in range(COLD_STARTS)]
    end = starts[-1] + MONITOR_FRAMES
    restarts = simulator.run("restarts", "".join("%d webui coldstart\n" % frame for frame in starts) +
                             "%d shot a.ppm\n%d quit\n" % (end, end + 1))
    results.check(len(re.findall(r"the NeXT starts again, as asked", restarts.log())) == COLD_STARTS, "restarts",
                  "each start asked for is made")
    results.check(len(START_LINE.findall(restarts.log())) == COLD_STARTS + 1, "restarts",
                  "the first start and each one asked for start the NeXT once")
    results.check(not restarts.logged(r"Previous stops|CPU halted"), "restarts", "and none stops or halts")
    results.check(white_pixels(restarts.read("a.ppm")) > MONITOR_WHITE_PIXELS, "restarts",
                  "the last reaches the ROM monitor")


def test_workspace(simulator, results, image):
    """NeXTSTEP starts from a copy of IMAGE to the Workspace, is switched off
    as a person does, with the power key and Return on its Power panel, and
    a key starts it again to the Workspace."""
    results.say("NeXTSTEP starts from a disk to the Workspace, switches off and starts again (PRVSLY_DISK)")
    name = "workspace"
    disks = os.path.join(OUT, name, "disks")
    os.makedirs(disks)
    disk = os.path.join(disks, "disk.img")
    # NeXTSTEP writes to its disk, so it gets a copy: a clone on APFS, which
    # costs no time and no space until it is written to.
    if subprocess.run(["cp", "-c", image, disk], check=False, stderr=subprocess.DEVNULL).returncode != 0:
        shutil.copy(image, disk)
    script = ("%d shot before.ppm\n%d shot up.ppm\n" % (WORKSPACE_NOT_YET, WORKSPACE_UP) +
              keys([(USAGE_F10, POWER_KEY), (USAGE_RETURN, POWER_PANEL_RETURN)]) +
              "%d shot off.ppm\n" % SWITCHED_OFF + key(USAGE_RETURN, SWITCH_ON) +
              "%d shot starting.ppm\n%d shot again.ppm\n%d quit\n" % (STARTING, WORKSPACE_AGAIN, WORKSPACE_AGAIN + 1))
    workspace = simulator.run(name, script, CUBE_TURBO + "[Boot]\nnBootDevice = 1\nbEnableDRAMTest = FALSE\n"
                                 "[HardDisk]\nszImageName0 = %s\nnDeviceType0 = 1\nbDiskInserted0 = TRUE\n"
                                 "[Ethernet]\nbEthernetConnected = TRUE\n" % disk,
                                 command_line=WORKSPACE_COMMAND_LINE, seconds=DISK_TEST_SECONDS)
    results.check(workspace.logged(r"SCSI disk 0: Insert .*disk\.img"), name, "the NeXT has the disk")
    results.check(workspace.logged(r"NeXTSTEP's time zone is the Pi's, in .*disk\.img"), name,
                  "NeXTSTEP is pointed at the Pi's time zone in the NeXT's disk before the NeXT starts")
    results.check(not screens.shows(workspace.read("before.ppm"), "workspace") and
                  screens.shows(workspace.read("up.ppm"), "workspace"), name,
                  "the Workspace is up by frame %d, and was not at %d" % (WORKSPACE_UP, WORKSPACE_NOT_YET))
    results.check(screens.shows(workspace.read("off.ppm"), "switched_off") and
                  len(re.findall(r"the NeXT switched itself off", workspace.log())) == 1, name,
                  "the power key and Return switch it off, and the Switched Off message says so")
    results.check(not screens.shows(workspace.read("starting.ppm"), "workspace") and
                  screens.shows(workspace.read("again.ppm"), "workspace"), name,
                  "a key starts it again, to the Workspace by frame %d" % WORKSPACE_AGAIN)
    results.check(not workspace.logged(RESIDUAL_BYTES_LINE), name, "no SCSI transfer logs a line about residual bytes")
    # Without its time server NeXTSTEP ends up with its disk's date, the day
    # of the disk's last write, which it writes to its RTC last.
    results.check(host_date(workspace.log()) is not None and rtc_date(workspace.log()) == host_date(workspace.log()), name,
                  "NeXTSTEP's clock is set to the host's date, not its disk's")


def test_card_system(simulator, results):
    """The program that puts a system onto a release's card image
    (boards/desktop/card-system/card_system.cpp), built beside the simulator:
    a call without its three words, a system the table does not know and an
    archive that is not the mirror's each end it with a line that says so, and
    nothing is written into the card's folder."""
    results.say("card-system refuses what is not a system's archive from the mirror")
    name = "cardsystem"
    card = Run(name).path("card")
    os.makedirs(card)
    program = os.path.join(os.path.dirname(simulator.program), CARD_SYSTEM_PROGRAM)
    for words, said in (([], CARD_SYSTEM_USAGE),
                        ([CARD_SYSTEM_ARCHIVE, "nextstep-0.0", card], CARD_SYSTEM_UNKNOWN),
                        ([CARD_SYSTEM_ARCHIVE, "nextstep-3.3", card], CARD_SYSTEM_NOT_THE_ARCHIVE),
                        ([os.path.join(card, "missing.7z"), "nextstep-3.3", card], CARD_SYSTEM_UNREADABLE)):
        done = subprocess.run([program] + words, capture_output=True, text=True, check=False)
        results.check(done.returncode == 1 and re.search(said, done.stderr) is not None and not os.listdir(card), name,
                      "%s: it ends with 1 and says %r" % (" ".join(words[1:2]) or "no words", said))


# The scenarios a run goes through, in their order, each a test of the
# simulator by the name the declarations of scripts/gates/coverage_exempt.txt
# give it. The Workspace's test, WORKSPACE_SCENARIO, follows them where
# PRVSLY_DISK names a disk.
SCENARIOS = (("machines", test_machines), ("missing_disk", test_missing_disk),
             ("written_meanwhile", test_written_meanwhile), ("refresh_rate", test_refresh_rate),
             ("keyboard", test_keyboard), ("menu", test_menu), ("no_start_disk", test_no_start_disk),
             ("f12_settings", test_f12_settings), ("network", test_network), ("halt", test_halt),
             ("sound", test_sound), ("requests", test_requests), ("card_system", test_card_system))
WORKSPACE_SCENARIO = "workspace"


def run_scenarios(simulator, results, scenarios):
    """Runs SCENARIOS, (name, test) pairs, with SIMULATOR, all at once: each
    runs its simulators one after the other in folders no other scenario
    uses, and the simulator, which never listens on a port in a run, waits
    for its script's frames, not for the clock. Each scenario keeps its lines
    in Results of its own, which RESULTS then says in SCENARIOS' order, each
    scenario's as soon as it and those before it have ended, and counts the
    failed checks of. Returns the names of the scenarios whose every check
    held, in that order."""
    def run(scenario):
        """Runs SCENARIO and returns its name and its Results."""
        name, test = scenario
        own = Results([])
        test(simulator, own)
        return name, own

    passed = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(len(scenarios), 1)) as pool:
        for name, own in pool.map(run, scenarios):
            for line in own.lines:
                results.say(line)
            results.failed += own.failed
            if own.failed == 0:
                passed.append(name)
    return passed


def main():
    """Runs every test, and writes the run's artifact for the coverage gate
    (scripts/gates/evidence.py); exits 1 if a check failed, 2 without the
    ROMs."""
    roms = os.environ.get("PRVSLY_ROMS", "")
    if not os.path.isdir(roms):
        print("Set PRVSLY_ROMS to a folder with your NeXT ROMs.", file=sys.stderr)
        return 2
    sanitize = os.environ.get("PRVSLY_SANITIZE", "1")
    shutil.rmtree(OUT, ignore_errors=True)
    collect_roms(roms, os.path.join(OUT, "roms"))
    simulator = Simulator(sanitize, os.path.join(OUT, "roms"))
    # What the simulator was just built from, which the artifact names.
    commit = version.commit(ROOT)
    built = evidence.working_blobs(evidence.declared_for(evidence.DESKTOP, evidence.read_declarations()), ROOT)
    results = Results()
    scenarios = list(SCENARIOS)
    image = os.environ.get("PRVSLY_DISK", "")
    if image:
        scenarios.append((WORKSPACE_SCENARIO, lambda simulator, results: test_workspace(simulator, results, image)))
    else:
        print("SKIP  workspace: PRVSLY_DISK is not set")
    passed = run_scenarios(simulator, results, scenarios)
    if sanitize == "1":
        print("Sanitizer reports")
        for name in sorted(os.listdir(OUT)):
            run = Run(name)
            if os.path.isfile(run.path("log.txt")):
                results.check(not SANITIZER_REPORT.search(run.log()), name, "no sanitizer report")
    artifact = evidence.record(evidence.DESKTOP, commit, passed, results.failed == 0, built, ROOT)
    print()
    print("All tests passed." if results.failed == 0 else "%d test(s) failed." % results.failed)
    print("The run's evidence for the coverage gate: %s" % os.path.relpath(artifact, ROOT))
    return 1 if results.failed else 0


if __name__ == "__main__":
    sys.exit(main())

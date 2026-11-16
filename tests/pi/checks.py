#!/usr/bin/env python3
"""Checks the NeXT running on a leased test Pi and prints one line a check.

    checks.py HOST [--kernel FILE] [--times N] [CHECK...] --who NAME

Without a CHECK it runs cores, menu, drag, load and scheduler, in that order.
restart and start run only where they are named, as each takes several minutes.

    cores      the cores' load from the admin's activity stream, and
               NeXTSTEP's speed and the i860's share over the same time, with
               NeXTSTEP as it is
    menu       the cores' load with the F12 menu open, and after it closed
    drag       a File Viewer clicked to the front and dragged by its title
               bar, compared pixel for pixel with itself before the drag, and
               dragged back to where it was, with where it came back to
    load       the File Viewer dragged to and fro for LOAD_SECONDS, with the
               cores' load meanwhile, and NeXTSTEP's speed and the i860's
               share over exactly the drag
    restart    NeXTSTEP shut down from its Power panel and the NeXT switched
               on again, with the seconds each step took
    start      NeXTSTEP shut down from its Power panel and the Pi restarted
               with the kernel it runs, then its Workspace, and the log
               since that start holding the line that says the Pi answers to
               its name and the line that says its clock is set from NTP
    scheduler  the yields and sleeps Circle's scheduler took from a core
               other than 0 since the Pi started, which have to be none, with
               the first of them as the Pi's log names it; it runs last, so
               it counts what the checks before it caused

--times N runs the named checks N times, round after round (a whole number of
1 or more, 1 where it is not given). With N above 1 each line names its
round, `HOST COMMIT round 3 of 30 NAME: TEXT`, a round in which a check did
not hold is finished and no further round starts, and a last line says how
many rounds held, `HOST COMMIT rounds: 30 of 30 held`, or `HOST COMMIT
rounds: 6 of 30 held, stopped after round 7`. The exit code is 0 only where
every round held. A kernel given with --kernel goes onto the Pi once, before
the first round.

The speed and the i860's share come from two readings of the admin's
structured state (testloop.system_state()), one before and one after, worked
out as the log's speed line works them out over its ten seconds
(shares_between()), and are printed as that line prints them:
`speed 59%, i860 57%`. The menu check reads from the same state whether the
menu shows, and the scheduler check reads its count there.

With --kernel, the kernel FILE goes onto the Pi first: NeXTSTEP is shut down
from its Power panel, the kernel is put on the card and the Pi restarted
into it (testloop.restart_into()), and the checks begin
SETTLE_AFTER_START_SECONDS after its Workspace shows. A FILE that is a
release rather than a test build (kernel_build.is_test_build()), as every
check needs a test build's routes, and a FILE the Pi would not take, one
built from uncommitted changes or not named as the kernel the Pi's firmware
loads (testloop.require_deployable()), are refused before anything on the
Pi changes. Where the kernel does not go onto the Pi after
the shutdown, or the NeXT does not show its Workspace on it, no check runs.

The restart and start checks and --kernel wait on the admin's stream of
state events (events.wait_for_state()), whose states say whether the NeXT
runs, the dialog Previous waits in, and what NeXTSTEP shows
(testloop.SCREEN_MEMBER): the Power panel, the Workspace, or something
else. A wait for the Workspace asks for a NeXT that runs with the Workspace
as the active application. A stream that cannot be opened, as after the
Pi's restart, is opened again until the wait's time is up. While a wait
runs, the lease is extended every LEASE_EXTEND_EVERY_SECONDS, so a wait as
long as the lease ends with its result before tests/pi/pilock.py run stops
the command. The menu check
asks the structured state again every STATE_POLL_SECONDS, as the events do
not name the F12 menu. The drag and load checks look at screenshots.

The restart check, and --kernel after a kernel that did not go onto the Pi,
switch the NeXT on with the admin's native restart_next once a state event
says it is switched off, as the power key does not switch it on from
Previously's Switched Off panel, and wait for a state event that says it
runs before they wait for its Workspace.

Each line begins with HOST, the commit of the kernel the Pi runs and the
check's name. The drag and load checks need the Workspace with a File Viewer
on it, the first window whose title bar is found from the top of the screen.
Every picture is compared with ImageMagick (`magick`), which has to be on the
PATH. The power key is pressed once to open the Power panel and never again
while NeXTSTEP takes its time (#210).

Where restart or start fails, and where the kernel given with --kernel does
not go onto the Pi or does not start on it, the Pi's log since its start is
kept in a file and the NeXT is brought back to its Workspace, with the
admin's native restart_next where it does not show it. The failure names
the file and says how the NeXT came back, so a --times run that stops there
leaves the Pi on its Workspace.

The command runs only for the session NAME and the lease token in
PILOCK_TOKEN that hold the Pi's lease (tests/pi/pilock.py), and gives the
lease MAX_LEASE_MINUTES more before each check and each step that waits,
and every LEASE_EXTEND_EVERY_SECONDS while it waits on the stream of state
events. It
exits with EXIT_OK where every check held, EXIT_FAILED where one did not,
and with testloop.py's codes for a missing lease or a wrong command line.
"""

import contextlib
import json
import math
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request

import events
import pilock
import screens
import testloop

import kernel_build  # scripts/build, on the path testloop.py puts it on: a test build told as check_card.py tells it

# The checks by their name on the command line, in the order they run. scheduler is the last, as its count holds
# what every check before it caused, the restart the start check made included.
ALL_CHECKS = ("cores", "menu", "drag", "load", "restart", "start", "scheduler")
# The checks that run where none is named: all but restart and start.
DEFAULT_CHECKS = ("cores", "menu", "drag", "load", "scheduler")
# The exit code where every check held: `0`.
EXIT_OK = testloop.EXIT_OK
# The exit code where a check did not hold or could not be done: `1`.
EXIT_FAILED = testloop.EXIT_FAILED
# The exit code for a wrong command line: `2`, as testloop.py's.
EXIT_USAGE = testloop.EXIT_USAGE

# The admin's stream of what the board does (kPathStream in
# interface/admin-board/activity_routes.cpp). It sends the cores' load five
# times a second (kCoresEverySeconds in interface/admin-board/activity_stream.hpp).
STREAM_PATH = "/api/activity/stream"
# What begins a line of the stream that carries an event's data, as Server-Sent Events have it.
STREAM_DATA_PREFIX = "data: "
# The member of an event that holds each core's load in percent (kKeyCores in
# interface/admin-board/activity_readings.cpp).
CORES_MEMBER = "cores"
# How long the cores' load is read for the cores and menu checks, in seconds: `5`, about 25 readings.
CORE_READING_SECONDS = 5
# The longest one read of the stream may wait, in seconds: `30`, as a Pi whose
# emulator never waits answers slowly (#205).
STREAM_TIMEOUT_SECONDS = 30
# The places a load in percent is printed with: `1`, as the stream gives it.
LOAD_PLACES = 1

# The members of the admin's structured state (testloop.system_state(), WriteState() in
# interface/admin-utcp/system_routes.cpp) the checks read. The latest reading of the counters NeXTSTEP's speed is
# measured by, an object, or null before the emulator's first tick (WriteSpeed() there).
SPEED_MEMBER = "speed"
# A reading's members: the machine's time of it, in microseconds since the Pi started; the m68k's clock; and the
# NeXTdimension's i860's, null without an active board.
UPTIME_MEMBER = "uptime_microseconds"
M68K_MEMBER = "m68k"
I860_MEMBER = "i860"
# A clock's members: the cycles its CPU ran or kept, and the clock in MHz they are measured against.
CYCLES_MEMBER = "cycles"
MEGAHERTZ_MEMBER = "megahertz"
# Whether the F12 menu shows, true or false. Previous's members, which say whether the NeXT runs, how often it
# started and the dialog it waits in, are testloop's (testloop.PREVIOUS_MEMBER), as testloop.deploy() reads them too.
MENU_MEMBER = "menu"
# The kernel's object, and in it the yields and sleeps Circle's scheduler took from a core other than 0 since the Pi
# started (WriteSystemState() in interface/admin-utcp/system_state.cpp, from CScheduler::GetSecondaryCoreCalls() in
# the Circle fork). The scheduler switches tasks for core 0 alone, so each of them is a fault in the kernel.
KERNEL_MEMBER = "kernel"
SCHEDULER_CALLS_MEMBER = "secondary_core_scheduler_calls"
# The native operation that switches the NeXT on where it waits switched off, as it starts it again where it runs
# (restart_next in interface/admin-utcp/tool_catalog.cpp). The power key does not switch on a NeXT whose Switched Off
# panel shows.
RESTART_NEXT_ROUTE = "/api/test/restart-next"
# The cycles of a clock that had no board in the earlier reading: `0`, from which SharesBetween() counts a board
# that came since.
NO_CYCLES = 0
# A share that is all of the clock's speed, which speed_factor() gives where no time or no clock is there: `1.0`.
WHOLE_SHARE = 1.0
# All of a share, in percent: `100`, as kPercent in emulator/previous/machine/machine_rules.cpp.
PERCENT = 100
# The part of a percent from which percent() rounds up: `0.5`, halves away from 0, as std::lround() rounds.
HALF_PERCENT = 0.5
# How often poll_structured_state() asks the structured state again, in seconds: `1`. The state is a small answer,
# unlike a screenshot.
STATE_POLL_SECONDS = 1
# What a wait on the stream of state events that ends without its state says (wait_on_state_stream()): what did not
# happen, the seconds the wait had, and the stream's own reason.
STREAM_FAILURE_FORMAT = "%s within %d s: %s"
# How often a wait on the stream of state events extends the lease while it waits, in seconds: `60` (lease_kept()).
# extend_lease() gives the lease pilock.MAX_LEASE_MINUTES from then, so a wait as long as the lease, or longer, ends
# with its result before tests/pi/pilock.py run stops the command pilock.STOP_GRACE_SECONDS before the lease runs out.
# Every other step of a check waits a few minutes at most, which the lease has left after the last extension.
LEASE_EXTEND_EVERY_SECONDS = 60

# How long the load check drags the window to and fro, in seconds: `60`.
LOAD_SECONDS = 60
# How far the load check drags the window each way, in the mouse's units: `120` across and `40` down.
LOAD_SWING = (120, 40)

# The mouse's units one request moves the pointer by at most: `2`, small
# enough that NeXTSTEP does not speed the pointer up.
MOUSE_STEP = 2
# The pause between two of those requests, in seconds: `0.03`.
MOUSE_PAUSE_SECONDS = 0.03
# The mouse's units that take the pointer into the top left corner from anywhere: `2400`, more than the screen's width.
HOME_DISTANCE = 2400
# The mouse's units one request moves the pointer by on its way there: `50`.
HOME_STEP = 50
# The mouse's buttons: none held, and the left one held (bit 0, testloop.mouse()).
NO_BUTTON = 0
LEFT_BUTTON = 1
# How long the button is held before and after a drag moves, in seconds: `0.5`.
BUTTON_SETTLE_SECONDS = 0.5
# How far the pointer moves for the mouse's units, at first: `0.57`, as measured on next4. Each move
# measures it again, so the pointer comes to its target in a few moves on either Pi.
FIRST_POINTER_SCALE = 0.57
# The moves the pointer gets to reach the title bar: `5`.
POINTER_MOVES = 5
# How far below the title bar's top the pointer is aimed, in pixels: `8`, the bar's middle.
POINTER_DROP = 8
# The share of the title bar from its left end at which the pointer is aimed: a third, left of the title's text.
POINTER_ALONG_DIVISOR = 3
# How far the pointer may lie off its target along the bar and across it, in pixels: `40` and `6`.
POINTER_SLACK = (40, 6)
# How much room the pointer takes around its tip, in pixels: from `8` left and above it to `32`
# right and below it, which holds NeXTSTEP's arrow.
POINTER_REACH_BEFORE = 8
POINTER_REACH_AFTER = 32
# How far a changed part of the screen may lie from the pointer's largest one and still be part of the pointer,
# in pixels: `40`, the room the arrow takes. An arrow half over a black title bar changes in parts that do not touch.
POINTER_SPAN = POINTER_REACH_BEFORE + POINTER_REACH_AFTER

# One object of ImageMagick's `-connected-components` with `connected-components:verbose=true`: its id, its box as
# WIDTHxHEIGHT+LEFT+TOP, its centroid, its area in pixels and its mean color, such as
# `  1: 11x16+431+27 434.6,34.6 94 gray(255)`.
COMPONENT_LINE = re.compile(r"^\s*\d+: (\d+)x(\d+)\+(\d+)\+(\d+) \S+ (\d+) (\S+)\s*$")
# The neighbors a pixel of a changed part touches: `8`, its corners as well, as the arrow's outline runs diagonally.
COMPONENT_NEIGHBORS = "8"
# The file in differences()'s folder that holds the last difference, white where a pixel differs and black elsewhere.
DIFFERENCE_FILE = "difference.png"

# How far the drag check drags the window, in the mouse's units: `150` across and `70` up or down,
# towards the middle of the screen.
DRAG_DISTANCE = (150, 70)
# How long the drag check lets NeXTSTEP draw after the drag before it looks, in seconds: `10`.
SETTLE_SECONDS = 10
# How many more screenshots the drag check takes until two in a row agree: `4`.
SETTLE_LOOKS = 4
# How often the drag check drags the window on after the way back, by the pixels it is still off, until its title bar
# is where it was: `3`. The mouse's units do not map to whole pixels, so the way back is not the way there.
BRING_BACK_TRIES = 3

# A title bar: a row of at least this many black pixels, `300`, which a File Viewer's has and the menus' do not.
TITLE_BAR_MIN = 300
# The first column of NeXTSTEP's dock, whose clock changes every minute: `1040`. Nothing right of it is compared.
DOCK_LEFT = 1040
# A pixel of the window's black frame and title bar, as a screenshot holds it.
BLACK = b"\x00\x00\x00"
# The bytes of one pixel of a screenshot (screens.BYTES_PER_PIXEL).
PIXEL_BYTES = screens.BYTES_PER_PIXEL

# The waits of the restart check, in seconds. The Power panel comes about two minutes after the power
# key with a NeXTdimension, and later still on a slow NeXT (#210): `900`. NeXTSTEP switches the NeXT off
# within `300` once the panel is confirmed. The NeXT starts to the Workspace within `900`.
PANEL_WAIT_SECONDS = 900
OFF_WAIT_SECONDS = 300
START_WAIT_SECONDS = 900
# How long switch_on() waits for a state event that says the NeXT is switched off, in seconds: `120`.
OFF_STATE_WAIT_SECONDS = 120
# How long switch_on() waits for a state event that says the NeXT runs once Previous took the request to switch it on,
# in seconds: `30`. A NeXT that waits for a start disk does not run.
RUN_WAIT_SECONDS = 30
# How long the menu check waits for the F12 menu to show and to close, in seconds: `120`.
MENU_WAIT_SECONDS = 120

# How long the start check waits for the log since the Pi's start to hold the line of the name's answer and the line of
# the clock, in seconds: `120`, counted from the Workspace. The network brings both up some seconds after the start.
NETWORK_LINES_WAIT_SECONDS = 120
# The line the network logs once the Pi answers to its name (responder.cpp), the name `next4` and its `.local`
# following `Answers to `, and the part of the line it logs once the clock is set from NTP (clock.cpp).
NAME_LINE_PATTERN = re.compile(r"Answers to \S+\.local")
CLOCK_LINE_MARK = "Time set from NTP: "
# What a missing line means, as the start check's failure names it.
NAME_MISSING = "the Pi does not answer to its name"
CLOCK_MISSING = "its clock is not set from NTP"
# What the first yield or sleep Circle's scheduler takes from a core other than 0 logs begins with: `Yield or sleep on
# core`, followed by the core and the return address.
SCHEDULER_LOG_MARK = "Yield or sleep on core"
# What a failure says where the Pi's log could not be read, with the reason (first_scheduler_call(), saved_log()).
LOG_UNREADABLE_FORMAT = "the Pi's log could not be read: %s"
# The file in saved_log()'s folder that keeps the Pi's log since its start.
LOG_FILE = "log.txt"
# How the name of a folder that keeps a check's files begins, with the name of the check or step: `checks-drag-` for
# the pictures of the drag check, `checks-start-` for the log of a start that failed.
FOLDER_PREFIX_FORMAT = "checks-%s-"

# The option that names a kernel to put on the Pi before the checks: `--kernel FILE`.
KERNEL_OPTION = "--kernel"
# The name of the step that puts that kernel on the Pi, as the folder of its log names it (saved_log()): `kernel`.
KERNEL_STEP = "kernel"
# The option that says how often the named checks run, round after round: `--times N`.
TIMES_OPTION = "--times"
# The fewest rounds, and the number of them where TIMES_OPTION is not given: `1`.
TIMES_MIN = 1
# What the number after TIMES_OPTION is made of: digits only.
TIMES_PATTERN = re.compile(r"[0-9]+")
# The number of the first round: `1`.
FIRST_ROUND = 1
# How long the checks wait after the Workspace of a kernel put on the Pi with KERNEL_OPTION shows, before the first
# check, in seconds: `60`.
SETTLE_AFTER_START_SECONDS = 60


class CheckFailed(testloop.TestLoopError):
    """A check whose result does not hold, with what it found."""


def note(text):
    """Prints TEXT as a line of progress on stderr, so stdout holds only the checks' lines."""
    print("checks: %s %s" % (time.strftime("%H:%M:%S"), text), file=sys.stderr, flush=True)


# The cores' load.

def core_readings(lines):
    """The cores' loads the stream lines LINES carry, as lists of percents, in their order.

    A line is one line of the stream without its line end. Only a data line
    whose object has a list under CORES_MEMBER counts; a gap, which the admin
    sends as null before it has read the cores twice, does not."""
    readings = []
    for line in lines:
        if not line.startswith(STREAM_DATA_PREFIX):
            continue
        try:
            event = json.loads(line[len(STREAM_DATA_PREFIX):])
        except ValueError:
            continue
        cores = event.get(CORES_MEMBER) if isinstance(event, dict) else None
        if isinstance(cores, list) and cores:
            readings.append([float(load) for load in cores])
    return readings


def mean_loads(readings):
    """Each core's mean load over READINGS, lists of percents of equal length; [] for none."""
    if not readings:
        return []
    return [statistics.fmean(core) for core in zip(*readings)]


def loads_text(loads):
    """LOADS, percents, as the text a check prints: `0.0 100.0 97.8 0.0`, or `none` for none."""
    return " ".join("%.*f" % (LOAD_PLACES, load) for load in loads) if loads else "none"


class CoreReader:
    """Reads the cores' load from HOST's activity stream in a thread of its own until stop()."""

    def __init__(self, host):
        """A reader of HOST's stream that is not started."""
        self.host = host
        self.lines = []
        self.error = None
        self._stopped = threading.Event()
        self._thread = threading.Thread(target=self._read, name="cores of %s" % host, daemon=True)

    def _read(self):
        """Keeps the stream's lines until stop(), and the error that ended it early, if one did."""
        address = testloop.answering(self.host)
        request = urllib.request.Request("http://%s%s" % (address, STREAM_PATH))
        try:
            with urllib.request.urlopen(request, timeout=STREAM_TIMEOUT_SECONDS) as stream:
                while not self._stopped.is_set():
                    line = stream.readline()
                    if not line:
                        break
                    self.lines.append(line.decode("utf-8", "replace").rstrip("\r\n"))
        except OSError as error:
            self.error = error

    def start(self):
        """Begins to read."""
        self._thread.start()
        return self

    def stop(self):
        """Ends the reading at the stream's next line and returns the readings (core_readings())."""
        self._stopped.set()
        self._thread.join(STREAM_TIMEOUT_SECONDS)
        readings = core_readings(list(self.lines))
        if not readings:
            raise CheckFailed("the activity stream gave no cores' load%s" % (": %s" % self.error if self.error else ""))
        return readings


def read_cores(host, seconds=CORE_READING_SECONDS):
    """Each core's mean load on HOST over SECONDS of its activity stream."""
    reader = CoreReader(host).start()
    time.sleep(seconds)
    return mean_loads(reader.stop())


# The speed, from the structured state.

def speed_reading(state):
    """The latest reading of the speed's counters in the structured STATE (SPEED_MEMBER), a dict. Raises CheckFailed
    where STATE has none: before the emulator's first tick, and from a kernel whose state gives no speed."""
    reading = state.get(SPEED_MEMBER)
    if not isinstance(reading, dict):
        raise CheckFailed("the structured state has no speed reading: %s"
                          % ("the emulator has not run yet" if SPEED_MEMBER in state else "the kernel gives none"))
    return reading


def speed_factor(cycles, megahertz, microseconds):
    """How fast CYCLES ran in MICROSECONDS against a clock of MEGAHERTZ, as a share of that clock's speed, WHOLE_SHARE
    for its speed; WHOLE_SHARE where MICROSECONDS or MEGAHERTZ is not above 0. SpeedFactor() in
    emulator/previous/machine/machine_rules.cpp, operation for operation in double precision."""
    if microseconds <= 0 or megahertz <= 0:
        return WHOLE_SHARE
    return float(cycles) / float(megahertz) / float(microseconds)


def percent(share):
    """SHARE, not below 0, in whole percent, rounded to the nearest and halves up, as Percent() in
    emulator/previous/machine/machine_rules.cpp rounds it with std::lround(): PERCENT for all of it."""
    scaled = share * PERCENT
    whole = math.floor(scaled)
    return int(whole) + (1 if scaled - whole >= HALF_PERCENT else 0)


def cycles_since(earlier, later, clock):
    """The cycles the counter of CLOCK (`m68k` or `i860`) ran from the count EARLIER to the count LATER. Raises
    CheckFailed where it went back, as it starts again from 0 with a NeXT that started again or a new board."""
    if later < earlier:
        raise CheckFailed("the %s's cycles went back from %d to %d between the two speed readings: its counter started "
                          "again" % (clock, earlier, later))
    return later - earlier


def shares_between(before, after):
    """NeXTSTEP's speed and the i860's share of its clock between the structured states BEFORE and AFTER, as
    (speed, i860): each a share, WHOLE_SHARE for all of it, i860 None where AFTER has no active NeXTdimension.

    SharesBetween() in emulator/previous/machine/machine_rules.cpp works them out the same way for the log's speed
    line, over its ten seconds: each counter's cycles between the two readings against its clock in AFTER and the
    microseconds between them, a board that BEFORE had not counted from NO_CYCLES. The two are kept the same by hand,
    and their tests use the same figures (TestShares in machine_test.cpp, SharesTest in checks_test.py). Where
    SharesBetween() would count on, this raises CheckFailed: for readings from two starts of the NeXT
    (testloop.STARTS_MEMBER), for a time or a counter that went back, as after the Pi or the NeXT started again,
    and for two readings of one moment, as the emulator publishes none while it is paused."""
    first, second = speed_reading(before), speed_reading(after)
    starts = tuple(state.get(testloop.PREVIOUS_MEMBER, {}).get(testloop.STARTS_MEMBER) for state in (before, after))
    if starts[0] != starts[1]:
        raise CheckFailed("the NeXT started again between the two speed readings (its start %s, then %s)" % starts)
    microseconds = second[UPTIME_MEMBER] - first[UPTIME_MEMBER]
    if microseconds < 0:
        raise CheckFailed("the speed reading went back from %d to %d microseconds: the Pi started again in between"
                          % (first[UPTIME_MEMBER], second[UPTIME_MEMBER]))
    if microseconds == 0:
        raise CheckFailed("no time passed between the two speed readings: the emulator did not run in between")
    m68k = second[M68K_MEMBER]
    speed = speed_factor(cycles_since(first[M68K_MEMBER][CYCLES_MEMBER], m68k[CYCLES_MEMBER], M68K_MEMBER),
                         m68k[MEGAHERTZ_MEMBER], microseconds)
    board = second.get(I860_MEMBER)
    if board is None:
        return speed, None
    earlier_board = first.get(I860_MEMBER)
    earlier = earlier_board[CYCLES_MEMBER] if earlier_board is not None else NO_CYCLES
    return speed, speed_factor(cycles_since(earlier, board[CYCLES_MEMBER], I860_MEMBER), board[MEGAHERTZ_MEMBER],
                               microseconds)


def speed_text(shares):
    """SHARES, (speed, i860) from shares_between(), as a check prints them, in percent as the log's speed line writes
    them: `speed 59%, i860 57%`, or `speed 100%` without a NeXTdimension."""
    speed, i860 = shares
    text = "speed %d%%" % percent(speed)
    return text if i860 is None else text + ", i860 %d%%" % percent(i860)


# The F12 menu, from the structured state, and the NeXT and what NeXTSTEP shows, from the stream of state events.

def poll_structured_state(host, holds, seconds, failure):
    """Waits until HOST's structured state (testloop.system_state()) holds, as HOLDS, a function of the state, says,
    asking it again every STATE_POLL_SECONDS, and returns that state. It serves wait_for_menu(), as the F12 menu
    (MENU_MEMBER) is in the structured state and not in the state events that wait_on_state_stream() waits on. Raises
    CheckFailed with FAILURE, what did not happen, and SECONDS after SECONDS."""
    deadline = time.monotonic() + seconds
    while True:
        state = testloop.system_state(host)
        if holds(state):
            return state
        if time.monotonic() >= deadline:
            raise CheckFailed("%s within %d s" % (failure, seconds))
        time.sleep(STATE_POLL_SECONDS)


def wait_on_state_stream(host, who, holds, seconds, failure):
    """Waits on HOST's stream of state events (events.wait_for_state()) for the first state for which HOLDS, a function
    of the state, is true, and returns that state. The stream sends the state at once when it opens, so a state that
    holds already ends the wait at once. The state events say whether the NeXT runs and what NeXTSTEP shows, but not
    whether the F12 menu shows, which poll_structured_state() waits for.

    The wait keeps WHO's lease of HOST while it waits (lease_kept()), so it ends with its result before
    tests/pi/pilock.py run stops the command, however long SECONDS is. It holds one stream for as long as it waits, as
    the admin keeps few of them (kTestStreamsInAll in interface/admin-utcp/system_routes.hpp) and a stream given up in
    between could go to another watcher.

    A stream that cannot be opened (testloop.NoAnswer), as a Pi that just restarted resets some connections, is opened
    again every testloop.POLL_SECONDS until SECONDS are up. Each opening is given the time that is left in whole
    seconds, rounded up, so the wait ends within a second of SECONDS. Raises CheckFailed (STREAM_FAILURE_FORMAT) with
    FAILURE, what did not happen, SECONDS and the stream's own reason where no such state comes within SECONDS, where
    the stream ends before one does, and where it cannot be opened by then. A CheckFailed that HOLDS raises passes
    through, and so does testloop.NoLease, which is no testloop.TestLoopError, from the stream and from the lease."""
    deadline = time.monotonic() + seconds
    with lease_kept(host, who):
        while True:
            try:
                return events.wait_for_state(host, holds, math.ceil(deadline - time.monotonic()))
            except CheckFailed:
                raise
            except testloop.NoAnswer as unanswered:
                if time.monotonic() + testloop.POLL_SECONDS >= deadline:
                    raise CheckFailed(STREAM_FAILURE_FORMAT % (failure, seconds, unanswered)) from None
                time.sleep(testloop.POLL_SECONDS)
            except testloop.TestLoopError as ended:
                raise CheckFailed(STREAM_FAILURE_FORMAT % (failure, seconds, ended)) from None


def screen_shown(state):
    """What STATE, the structured state or a state event's, says NeXTSTEP shows (testloop.SCREEN_MEMBER in
    testloop.PREVIOUS_MEMBER): testloop.WORKSPACE_SCREEN, testloop.POWER_PANEL_SCREEN, or the kernel's name for
    anything else. Raises CheckFailed for a kernel whose state does not say, and names testloop.py deploy, which tells
    the screen from screenshots and so puts a kernel that does say on such a Pi."""
    screen = state.get(testloop.PREVIOUS_MEMBER, {}).get(testloop.SCREEN_MEMBER)
    if not isinstance(screen, str):
        raise CheckFailed("the NeXT's state does not say what NeXTSTEP shows: the kernel gives no %s, and testloop.py "
                          "deploy puts one that does on the Pi" % testloop.SCREEN_MEMBER)
    return screen


def next_not_running(state):
    """Whether STATE says the NeXT does not run (testloop.next_running()), as once it switched itself off."""
    return not testloop.next_running(state)


def workspace_shown(state):
    """Whether STATE says the NeXT runs (testloop.next_running()) with NeXTSTEP's Workspace as the active application
    (testloop.WORKSPACE_SCREEN). Raises CheckFailed for a kernel whose state does not say what NeXTSTEP shows
    (screen_shown())."""
    return screen_shown(state) == testloop.WORKSPACE_SCREEN and testloop.next_running(state)


def panel_or_not_running(state):
    """Whether STATE says NeXTSTEP's Power panel shows (testloop.POWER_PANEL_SCREEN) or the NeXT does not run, either of
    which ends power_off()'s wait for the panel. Raises CheckFailed for a kernel whose state does not say what NeXTSTEP
    shows while the NeXT runs (screen_shown())."""
    return next_not_running(state) or screen_shown(state) == testloop.POWER_PANEL_SCREEN


def wait_for_workspace(host, who):
    """Waits on HOST's stream of state events for WHO's lease, up to START_WAIT_SECONDS, until the NeXT runs with its
    Workspace as the active application (workspace_shown(), wait_on_state_stream())."""
    wait_on_state_stream(host, who, workspace_shown, START_WAIT_SECONDS,
                         "the NeXT did not run with its Workspace shown")


def menu_shown(state):
    """Whether the structured STATE says the F12 menu shows (MENU_MEMBER). Raises CheckFailed for a kernel whose state
    does not say."""
    shown = state.get(MENU_MEMBER)
    if not isinstance(shown, bool):
        raise CheckFailed("the structured state does not say whether the F12 menu shows: the kernel gives no %s"
                          % MENU_MEMBER)
    return shown


def wait_for_menu(host, shown, seconds=MENU_WAIT_SECONDS):
    """Waits until HOST's structured state says the F12 menu shows, where SHOWN, or no longer shows, where not
    (poll_structured_state()). Raises CheckFailed after SECONDS."""
    poll_structured_state(host, lambda state: menu_shown(state) == shown, seconds,
                          "the F12 menu did not show" if shown else "the F12 menu did not close")


# Circle's scheduler, from the structured state.

def scheduler_calls(state):
    """The yields and sleeps Circle's scheduler took from a core other than 0 since the Pi started, as the structured
    STATE counts them (SCHEDULER_CALLS_MEMBER in KERNEL_MEMBER). Raises CheckFailed for a kernel whose state does not
    count them."""
    kernel = state.get(KERNEL_MEMBER)
    calls = kernel.get(SCHEDULER_CALLS_MEMBER) if isinstance(kernel, dict) else None
    if isinstance(calls, bool) or not isinstance(calls, int):
        raise CheckFailed("the structured state does not count the calls Circle's scheduler took from another core: "
                          "the kernel gives no %s" % SCHEDULER_CALLS_MEMBER)
    return calls


# Pictures.

def title_bar(ppm, left_of=DOCK_LEFT):
    """The first title bar from the top of the screenshot PPM, left of the column LEFT_OF, as (left,
    top, width) in pixels, or None where there is none.

    A title bar is the first row that holds a run of at least TITLE_BAR_MIN
    black pixels; its run is taken to its end, which is the bar's right end."""
    width, height, pixels = screens.picture(ppm)
    run = BLACK * TITLE_BAR_MIN
    for top in range(height):
        row = pixels[top * width * PIXEL_BYTES:(top * width + min(width, left_of)) * PIXEL_BYTES]
        start = row.find(run)
        while start >= 0 and start % PIXEL_BYTES:
            start = row.find(run, start + 1)
        if start < 0:
            continue
        end = start + len(run)
        while row[end:end + PIXEL_BYTES] == BLACK:
            end += PIXEL_BYTES
        return start // PIXEL_BYTES, top, (end - start) // PIXEL_BYTES
    return None


def window_height(ppm, left, top):
    """The height of the window whose title bar's top left pixel is at LEFT, TOP in the screenshot
    PPM: the rows from TOP down that are black in the column LEFT, its frame's left edge."""
    width, height, pixels = screens.picture(ppm)
    bottom = top
    while bottom < height and pixels[(bottom * width + left) * PIXEL_BYTES:(bottom * width + left + 1) * PIXEL_BYTES] == BLACK:
        bottom += 1
    return bottom - top


def pointer_target(bar):
    """Where the pointer grabs the title bar BAR, (left, top, width): a third along it, in its middle."""
    left, top, width = bar
    return left + width // POINTER_ALONG_DIVISOR, top + POINTER_DROP


def pointer_box(tip):
    """The box (left, top, right, bottom) NeXTSTEP's arrow may cover with its tip at TIP, (x, y)."""
    x, y = tip
    return x - POINTER_REACH_BEFORE, y - POINTER_REACH_BEFORE, x + POINTER_REACH_AFTER, y + POINTER_REACH_AFTER


def near(point, target, slack=POINTER_SLACK):
    """True where POINT lies within SLACK, (across, up and down), of TARGET."""
    return abs(point[0] - target[0]) <= slack[0] and abs(point[1] - target[1]) <= slack[1]


def drag_direction(bar, screen_size, distance=DRAG_DISTANCE):
    """The drag, in the mouse's units, that takes the window with title bar BAR towards the middle of a
    screen of SCREEN_SIZE, (width, height), by DISTANCE, (across, up or down)."""
    left, top, width = bar
    across = distance[0] if left + width // 2 < screen_size[0] // 2 else -distance[0]
    down = distance[1] if top < screen_size[1] // 2 else -distance[1]
    return across, down


def pixels_per_unit(shift, asked):
    """How many pixels the window moved for each mouse unit a drag asked, per axis, as (across, down): SHIFT, the
    pixels it moved by, over ASKED, the mouse's units the drag asked. FIRST_POINTER_SCALE for an axis on which the
    window did not move in the direction asked or on which nothing was asked, as no ratio is measured there."""
    return tuple(moved / units if units and moved / units > 0 else FIRST_POINTER_SCALE
                 for moved, units in zip(shift, asked))


def return_units(remaining, ratios):
    """The drag, in the mouse's units as (across, down), that moves a window by REMAINING pixels, (across, down), at
    RATIOS pixels a unit, (across, down) and each above 0: the pixels over the ratio, rounded away from 0, so that an
    axis on which a pixel is left to go is never given 0 units, and 0 on an axis with nothing left."""
    return tuple(0 if pixels == 0 else int(math.copysign(math.ceil(abs(pixels) / ratio), pixels))
                 for pixels, ratio in zip(remaining, ratios))


def magick(*arguments):
    """Runs ImageMagick's magick with ARGUMENTS and returns what it printed on stdout. Raises
    CheckFailed where it is not installed or fails."""
    if shutil.which("magick") is None:
        raise CheckFailed("ImageMagick's magick is not on the PATH (brew install imagemagick)")
    done = subprocess.run(["magick", *arguments], capture_output=True, text=True)
    if done.returncode != 0:
        raise CheckFailed("magick %s failed: %s" % (" ".join(arguments), done.stderr.strip()))
    return done.stdout.strip()


def differences(first, second, folder, masks=()):
    """The pixels in which the pictures FIRST and SECOND, binary PPMs of one size, differ, as (count,
    box): box is (left, top, right, bottom) around them, None where none differs.

    Each box of MASKS, (left, top, right, bottom), is painted black in both
    before they are compared. The pictures and the difference are files in
    FOLDER. A pixel differs where any of its channels does, by any amount:
    the difference of the two is taken channel by channel, the largest of a
    pixel's channels kept, and every pixel above 0 counted. ImageMagick's
    own `compare -metric AE` gives no count of pixels in version 7.1.2,
    where one pixel whose red differs by 1 comes out as 85.67."""
    paths = []
    for name, ppm in (("first", first), ("second", second)):
        path = os.path.join(folder, "%s.ppm" % name)
        with open(path, "wb") as picture_file:
            picture_file.write(ppm)
        paths.append(path)
    painted = []
    for box in masks:
        painted += ["-fill", "black", "-draw", "rectangle %d,%d %d,%d" % (box[0], box[1], box[2] - 1, box[3] - 1)]
    difference = os.path.join(folder, DIFFERENCE_FILE)
    found = magick("(", paths[0], *painted, ")", "(", paths[1], *painted, ")", "-compose", "difference", "-composite",
                   "-separate", "-evaluate-sequence", "max", "-threshold", "0", "-write", difference,
                   "-format", "%[fx:round(mean*w*h)] %@", "info:")
    count_text, _, geometry = found.partition(" ")
    count = int(float(count_text))
    if count == 0:
        return 0, None
    size, _, offset = geometry.partition("+")
    box_width, _, box_height = size.partition("x")
    box_left, _, box_top = offset.partition("+")
    return count, (int(box_left), int(box_top), int(box_left) + int(box_width), int(box_top) + int(box_height))


def is_background(color):
    """True where COLOR, a mean color as ImageMagick names it (`gray(0)`, `srgb(0,0,0)`, `black`), is black: the
    part of a difference in which nothing changed."""
    numbers = re.findall(r"\d+(?:\.\d+)?", color)
    return color == "black" or (bool(numbers) and not any(float(number) for number in numbers))


def changed_parts(objects):
    """The changed parts that ImageMagick's verbose `-connected-components` text OBJECTS lists for a difference, as
    (left, top, right, bottom, area): each box with its right and bottom excluded, and its pixels. The black parts,
    in which nothing changed, are left out."""
    parts = []
    for line in objects.splitlines():
        match = COMPONENT_LINE.match(line)
        if match is None or is_background(match.group(6)):
            continue
        width, height, left, top, area = (int(match.group(index)) for index in range(1, 6))
        parts.append((left, top, left + width, top + height, area))
    return parts


def pointer_tip(parts, span=POINTER_SPAN):
    """Where the pointer's tip is among the changed PARTS (changed_parts()): the top left of the largest part together
    with every part that lies within SPAN of it, or None where there is no part.

    The pointer is the largest thing that changes when it moves. A part
    further off, such as a text field's blinking cursor, is something else."""
    if not parts:
        return None
    largest = max(parts, key=lambda part: part[4])
    near_parts = [part for part in parts
                  if part[0] >= largest[0] - span and part[1] >= largest[1] - span
                  and part[2] <= largest[2] + span and part[3] <= largest[3] + span]
    return min(part[0] for part in near_parts), min(part[1] for part in near_parts)


def crop(ppm, box):
    """The part BOX, (left, top, right, bottom), of the binary PPM PPM, as a binary PPM."""
    rows = screens.region_rows(ppm, box)
    return b"P6\n%d %d\n255\n" % (box[2] - box[0], box[3] - box[1]) + b"".join(rows)


def screen_only(ppm):
    """The part of the screenshot PPM left of the dock, which the checks compare."""
    _, height, _ = screens.picture(ppm)
    return crop(ppm, (0, 0, DOCK_LEFT, height))


# The pointer and the mouse.

def move(host, dx, dy, buttons=NO_BUTTON, step=MOUSE_STEP):
    """Moves HOST's pointer by DX, DY in the mouse's units, STEP at most a request, holding BUTTONS."""
    while dx or dy:
        part_x = max(-step, min(step, dx))
        part_y = max(-step, min(step, dy))
        testloop.mouse(host, part_x, part_y, buttons)
        dx -= part_x
        dy -= part_y
        time.sleep(MOUSE_PAUSE_SECONDS)


def pointer_moved(before, after, old_tip, folder):
    """Where the pointer's tip is in the screenshot AFTER, having been at OLD_TIP in BEFORE: pointer_tip() of the
    parts that changed, leaving out the pointer's old box. None where nothing changed."""
    count, _ = differences(screen_only(before), screen_only(after), folder, [pointer_box(old_tip)])
    if count == 0:
        return None
    objects = magick(os.path.join(folder, DIFFERENCE_FILE), "-define", "connected-components:verbose=true",
                     "-connected-components", COMPONENT_NEIGHBORS, "null:")
    return pointer_tip(changed_parts(objects))


def grab_title_bar(host, folder):
    """Takes HOST's pointer to the File Viewer's title bar. Returns the screenshot with the pointer
    there, the bar (left, top, width) and the pointer's tip. Raises CheckFailed where there is no
    title bar or the pointer does not get there.

    Each move's screenshot is compared with the one taken at home, the pointer in the top left corner, never with the
    one before the move: the box of the pointer's old tip is left out of a comparison, and a pointer that moved by
    little lies wholly inside it, so only its outline over a black title bar would show, and nothing outside the box."""
    move(host, -HOME_DISTANCE, -HOME_DISTANCE, step=HOME_STEP)
    home = testloop.screenshot(host)
    bar = title_bar(home)
    if bar is None:
        raise CheckFailed("no title bar on the screen: a File Viewer has to be open on the Workspace")
    target = pointer_target(bar)
    home_tip = tip = (0, 0)
    scale = [FIRST_POINTER_SCALE, FIRST_POINTER_SCALE]
    for _ in range(POINTER_MOVES):
        asked = [round((target[axis] - tip[axis]) / scale[axis]) for axis in (0, 1)]
        move(host, asked[0], asked[1])
        after = testloop.screenshot(host)
        found = pointer_moved(home, after, home_tip, folder)
        if found is None:
            raise CheckFailed("the pointer did not move")
        for axis in (0, 1):
            if asked[axis] and found[axis] != tip[axis]:
                scale[axis] = (found[axis] - tip[axis]) / asked[axis]
        tip = found
        if near(tip, target):
            return after, bar, tip
    raise CheckFailed("the pointer came to %s, not to the title bar at %s" % (tip, target))


def click(host):
    """Clicks HOST's left button where the pointer is: down, BUTTON_SETTLE_SECONDS, and up."""
    testloop.mouse(host, 0, 0, LEFT_BUTTON)
    try:
        time.sleep(BUTTON_SETTLE_SECONDS)
    finally:
        testloop.mouse(host, 0, 0, NO_BUTTON)


def drag(host, dx, dy):
    """Drags with HOST's left button held: down, a move by DX, DY in the mouse's units, and up."""
    testloop.mouse(host, 0, 0, LEFT_BUTTON)
    try:
        time.sleep(BUTTON_SETTLE_SECONDS)
        move(host, dx, dy, LEFT_BUTTON)
        time.sleep(BUTTON_SETTLE_SECONDS)
    finally:
        testloop.mouse(host, 0, 0, NO_BUTTON)


def settled_screenshot(host, folder):
    """HOST's screen once NeXTSTEP has drawn: after SETTLE_SECONDS, the first of two screenshots in a
    row that agree left of the dock. Raises CheckFailed where none agree in SETTLE_LOOKS more."""
    time.sleep(SETTLE_SECONDS)
    picture = testloop.screenshot(host)
    for _ in range(SETTLE_LOOKS):
        again = testloop.screenshot(host)
        if differences(screen_only(picture), screen_only(again), folder)[0] == 0:
            return picture
        picture = again
    raise CheckFailed("the screen kept changing after the drag")


def bring_back(host, folder, bar, ratios):
    """Drags HOST's File Viewer on, after the way back, until its title bar is at BAR, (left, top, width), where it was
    before the drag, or BRING_BACK_TRIES drags have been made. Each drag is by the pixels the bar is still off,
    converted with RATIOS, the pixels a mouse unit moved the window in the first drag (pixels_per_unit()), and is
    followed by a settled screenshot (settled_screenshot()) in FOLDER. Returns the bar's last position as (left, top),
    which is not BAR's where the tries ran out. Raises CheckFailed where the title bar is gone."""
    for attempt in range(BRING_BACK_TRIES + 1):
        back = title_bar(settled_screenshot(host, folder))
        if back is None:
            raise CheckFailed("the title bar is gone after the way back; pictures in %s" % folder)
        remaining = (bar[0] - back[0], bar[1] - back[1])
        if remaining == (0, 0) or attempt == BRING_BACK_TRIES:
            return back[0], back[1]
        drag(host, *return_units(remaining, ratios))


# The checks. Each returns the text of its line and raises CheckFailed where it does not hold.

def check_cores(host):
    """The cores' load, and NeXTSTEP's speed and the i860's share between a reading of the structured state before
    the load is read and one after, with NeXTSTEP as it is."""
    before = testloop.system_state(host)
    loads = read_cores(host)
    after = testloop.system_state(host)
    return "cores %s; %s" % (loads_text(loads), speed_text(shares_between(before, after)))


def check_menu(host):
    """The cores' load with the F12 menu open and after it closed. F12 is pressed once to open the menu and once to
    close it, and each time the structured state is asked until it says so (wait_for_menu()). The NeXT has to run
    with no dialog of Previous's and no menu showing before."""
    state = testloop.system_state(host)
    if menu_shown(state):
        raise CheckFailed("the F12 menu shows already")
    previous = state.get(testloop.PREVIOUS_MEMBER, {})
    if not testloop.next_running(state) or previous.get(testloop.DIALOG_MEMBER) != testloop.NO_DIALOG:
        raise CheckFailed("the NeXT does not run in NeXTSTEP: running %s, dialog %s"
                          % (previous.get(testloop.RUNNING_MEMBER), previous.get(testloop.DIALOG_MEMBER)))
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, True)
    opened = read_cores(host)
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, False)
    closed = read_cores(host)
    return "open: cores %s; closed: cores %s" % (loads_text(opened), loads_text(closed))


def check_drag(host):
    """A File Viewer dragged by its title bar is the same window pixel for pixel, and is dragged back to where it was.

    The way back is by the mouse's units of the way there, which does not bring the window back to the pixel, so it is
    dragged on by the pixels it is still off (bring_back()). The line ends with where its title bar came back to, `back
    at 137,87`, or by how many pixels it is still off after BRING_BACK_TRIES, `back 1,0 off`, which does not fail the
    check. A title bar that is gone after the way back does.

    It is clicked first, so that it is the key window in front of the others
    before it is compared: a window that becomes the key window draws its
    title bar black, and one in front shows what another covered."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "drag")
    _, bar, tip = grab_title_bar(host, folder)
    click(host)
    picture = settled_screenshot(host, folder)
    if title_bar(picture) != bar:
        raise CheckFailed("the title bar at %s moved when it was clicked; pictures in %s" % (bar, folder))
    width, height, _ = screens.picture(picture)
    window = (bar[0], bar[1], bar[0] + bar[2], bar[1] + window_height(picture, bar[0], bar[1]))
    dx, dy = drag_direction(bar, (width, height))
    drag(host, dx, dy)
    moved = settled_screenshot(host, folder)
    new_bar = title_bar(moved)
    if new_bar is None or new_bar[2] != bar[2]:
        raise CheckFailed("the title bar is gone after the drag; pictures in %s" % folder)
    shift = (new_bar[0] - bar[0], new_bar[1] - bar[1])
    if shift == (0, 0):
        raise CheckFailed("the window did not move; pictures in %s" % folder)
    new_window = (window[0] + shift[0], window[1] + shift[1], window[2] + shift[0], window[3] + shift[1])
    if new_window[0] < 0 or new_window[1] < 0 or new_window[2] > DOCK_LEFT or new_window[3] > height:
        raise CheckFailed("the window went off the screen to %s; pictures in %s" % (new_window, folder))
    relative_tip = (tip[0] - window[0], tip[1] - window[1])
    count, box = differences(crop(picture, window), crop(moved, new_window), folder, [pointer_box(relative_tip)])
    drag(host, -dx, -dy)
    back = bring_back(host, folder, bar, pixels_per_unit(shift, (dx, dy)))
    compared = (window[2] - window[0]) * (window[3] - window[1])
    text = "window %dx%d at %d,%d moved by %d,%d: %d of %d pixels differ, " % (
        window[2] - window[0], window[3] - window[1], window[0], window[1], shift[0], shift[1], count, compared)
    if back == (bar[0], bar[1]):
        text += "back at %d,%d" % back
    else:
        text += "back %d,%d off" % (back[0] - bar[0], back[1] - bar[1])
    if count:
        raise CheckFailed("%s, within %s of the window; pictures in %s" % (text, box, folder))
    shutil.rmtree(folder)
    return text


def check_load(host):
    """The File Viewer dragged to and fro for LOAD_SECONDS: the cores' load meanwhile, and NeXTSTEP's speed and the
    i860's share between a reading of the structured state just before the button goes down and one just after it
    comes up."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "load")
    grab_title_bar(host, folder)
    shutil.rmtree(folder)
    reader = CoreReader(host).start()
    before = testloop.system_state(host)
    started = time.monotonic()
    testloop.mouse(host, 0, 0, LEFT_BUTTON)
    try:
        while time.monotonic() - started < LOAD_SECONDS:
            move(host, LOAD_SWING[0], LOAD_SWING[1], LEFT_BUTTON)
            move(host, -LOAD_SWING[0], -LOAD_SWING[1], LEFT_BUTTON)
    finally:
        testloop.mouse(host, 0, 0, NO_BUTTON)
    after = testloop.system_state(host)
    dragged = time.monotonic() - started
    loads = mean_loads(reader.stop())
    return "dragged for %d s: cores %s; %s" % (dragged, loads_text(loads), speed_text(shares_between(before, after)))


def first_scheduler_call(host):
    """What HOST's log since its start says of the first yield or sleep Circle's scheduler took from a core other than
    0, as a clause of the scheduler check's failure: the line that holds SCHEDULER_LOG_MARK, in quotes, or that the log
    has none or could not be read."""
    try:
        log = testloop.log_since_start(host)
    except testloop.TestLoopError as failure:
        return LOG_UNREADABLE_FORMAT % failure
    for line in log.splitlines():
        if SCHEDULER_LOG_MARK in line:
            return 'the first, as the Pi\'s log has it: "%s"' % line.strip()
    return 'the Pi\'s log has no line with "%s"' % SCHEDULER_LOG_MARK


def check_scheduler(host):
    """No yield and no sleep reached Circle's scheduler from a core other than 0 since HOST started
    (scheduler_calls()). The scheduler contains such a call and logs the first with its core and its return address,
    so one that is counted has done no harm and still names a caller that has to go. Where the count is not 0, the
    failure quotes that line of HOST's log since its start (first_scheduler_call()); the count is the reason the check
    fails."""
    calls = scheduler_calls(testloop.system_state(host))
    if calls:
        raise CheckFailed("Circle's scheduler took %d yields or sleeps from a core other than 0 since the Pi started; %s"
                          % (calls, first_scheduler_call(host)))
    return "no yield or sleep from a core other than 0 since the Pi started"


def power_off(host, who):
    """Shuts NeXTSTEP down on HOST from its Power panel for WHO's lease: the power key once, a wait on the stream of
    state events (wait_on_state_stream()) of up to PANEL_WAIT_SECONDS for the panel without pressing the key again,
    and Return. Returns once a state event says the NeXT no longer runs, with the seconds until the panel and from
    Return until then. Each of its waits keeps the lease while it waits.

    Raises CheckFailed before any key where the structured state does not say the NeXT runs with its Workspace
    (workspace_shown()), and where the kernel's state does not say what NeXTSTEP shows. Raises CheckFailed where the
    panel does not come, where the NeXT switches itself off without it, and where it still runs OFF_WAIT_SECONDS after
    Return."""
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    started = time.monotonic()
    testloop.key(host, testloop.USAGE_F10)
    state = wait_on_state_stream(host, who, panel_or_not_running, PANEL_WAIT_SECONDS,
                                 "no Power panel after the power key")
    if next_not_running(state):
        raise CheckFailed("the NeXT switched itself off without its Power panel after %d s" % (time.monotonic() - started))
    panel = time.monotonic() - started
    confirmed = time.monotonic()
    testloop.key(host, testloop.USAGE_RETURN)
    wait_on_state_stream(host, who, next_not_running, OFF_WAIT_SECONDS,
                         "the NeXT did not switch itself off after Return")
    return panel, time.monotonic() - confirmed


def switch_on(host, who):
    """Switches the NeXT on HOST on for WHO's lease once a state event says it is switched off
    (testloop.next_switched_off()), and returns the seconds from the request until the Workspace (start_next()).

    Raises CheckFailed where no state event says switched off within OFF_STATE_WAIT_SECONDS, and as start_next()
    does."""
    wait_on_state_stream(host, who, testloop.next_switched_off, OFF_STATE_WAIT_SECONDS,
                         "the NeXT did not show that it is switched off")
    return start_next(host, who)


def start_next(host, who):
    """Starts the NeXT on HOST for WHO's lease with the native operation at RESTART_NEXT_ROUTE, sent once
    (testloop.native_action()), which switches on a NeXT that is switched off and starts one that runs again at once,
    without a shutdown. Returns the seconds from that request until the Workspace. Each of its waits is one on the
    stream of state events (wait_on_state_stream()), which keeps the lease while it waits.

    Raises CheckFailed where Previous does not take the request, where no state event says the NeXT runs within
    RUN_WAIT_SECONDS of it, and where the NeXT does not run with its Workspace within START_WAIT_SECONDS
    (wait_for_workspace())."""
    started = time.monotonic()
    accepted, reason = testloop.native_action(host, RESTART_NEXT_ROUTE)
    if not accepted:
        raise CheckFailed("Previous did not take the request to start the NeXT: %s" % reason)
    wait_on_state_stream(host, who, testloop.next_running, RUN_WAIT_SECONDS,
                         "the NeXT did not run after the request to start it")
    wait_for_workspace(host, who)
    return time.monotonic() - started


def check_restart(host, who):
    """NeXTSTEP shut down from its Power panel and the NeXT switched on again, timed step by step."""
    panel, off = power_off(host, who)
    start = switch_on(host, who)
    return "Power panel after %d s, switched off %d s after Return, Workspace %d s after it was switched on" % (
        panel, off, start)


def wait_for_network_lines(host):
    """Waits until HOST's log since its start (testloop.log_since_start()) holds the line that says the Pi answers to
    its name (NAME_LINE_PATTERN) and the line that says its clock is set from NTP (CLOCK_LINE_MARK), asking every
    testloop.POLL_SECONDS. Raises CheckFailed after NETWORK_LINES_WAIT_SECONDS and says which of them is missing
    (NAME_MISSING, CLOCK_MISSING)."""
    deadline = time.monotonic() + NETWORK_LINES_WAIT_SECONDS
    while True:
        log = testloop.log_since_start(host)
        missing = [meaning for holds, meaning in ((NAME_LINE_PATTERN.search(log), NAME_MISSING),
                                                  (CLOCK_LINE_MARK in log, CLOCK_MISSING)) if not holds]
        if not missing:
            return
        if time.monotonic() >= deadline:
            raise CheckFailed("%s within %d s of the Workspace" % (" and ".join(missing), NETWORK_LINES_WAIT_SECONDS))
        time.sleep(testloop.POLL_SECONDS)


def check_start(host, who):
    """The Pi started with the kernel it runs: NeXTSTEP shut down from its Power panel (power_off()), the Pi restarted
    with the kernel on its card, which has to report the commit it reported before as a test build
    (testloop.restart()), the NeXT running with its Workspace within START_WAIT_SECONDS (wait_for_workspace()), and the
    log since the start holding the lines of the name and the clock (wait_for_network_lines()). The lease is extended
    before the restart, and each wait on the stream of state events keeps it while it waits. Returns the seconds each
    step took."""
    commit = testloop.status(host).get("commit")
    panel, off = power_off(host, who)
    extend_lease(host, who)
    restarted = time.monotonic()
    testloop.restart(host, commit)
    answered = time.monotonic()
    wait_for_workspace(host, who)
    workspace = time.monotonic()
    wait_for_network_lines(host)
    return ("Power panel after %d s, switched off %d s after Return, Pi answered %d s after the restart request, "
            "Workspace %d s after that, answers to its name and its clock is set"
            % (panel, off, answered - restarted, workspace - answered))


def saved_log(host, name):
    """Keeps HOST's log since its start (testloop.log_since_start()) in LOG_FILE of a new folder named after the check
    or step NAME (FOLDER_PREFIX_FORMAT), and says where, as a clause of a failure's message. Says why where the log
    could not be read (LOG_UNREADABLE_FORMAT), and makes no folder then."""
    try:
        log = testloop.log_since_start(host)
    except testloop.TestLoopError as failure:
        return LOG_UNREADABLE_FORMAT % failure
    path = os.path.join(tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % name), LOG_FILE)
    testloop.save(path, log.encode("utf-8"))
    return "the Pi's log since its start in %s" % path


def recovered(host, who):
    """Brings the NeXT on HOST back to its Workspace for WHO's lease after a step that may have left it elsewhere, and
    says how that went, as a clause of a failure's message. A NeXT whose structured state says it runs with its
    Workspace (workspace_shown()) is left as it is. Any other, switched off, hanging in its start or showing the Power
    panel, is started with restart_next (start_next()), which starts a NeXT that runs without a shutdown."""
    try:
        if workspace_shown(testloop.system_state(host)):
            return "the NeXT shows its Workspace"
        seconds = start_next(host, who)
    except testloop.TestLoopError as failure:
        return "the NeXT could not be brought back to its Workspace: %s" % failure
    return "the NeXT was started again and showed its Workspace after %d s" % seconds


def after_failed_start(host, who, name, failure):
    """What the failure FAILURE, a testloop.TestLoopError, of the check or step NAME that shut NeXTSTEP down on HOST or
    started the NeXT there says: its own message, where HOST's log since its start is kept (saved_log()), and how the
    NeXT came back to its Workspace for WHO's lease (recovered()). The log is read first, so it holds the failed start
    and not the NeXT's start afterwards."""
    return "%s; %s; %s" % (failure, saved_log(host, name), recovered(host, who))


def put_kernel(host, kernel, who):
    """Puts the kernel at KERNEL on HOST for WHO's lease and waits for NeXTSTEP on it: NeXTSTEP shut down from its
    Power panel (power_off()), the kernel put on the card and the Pi restarted into it (testloop.restart_into()),
    which has to report the commit the kernel's banner names, the NeXT running with its Workspace
    (wait_for_workspace()), and SETTLE_AFTER_START_SECONDS more.
    Returns the status of the Pi on the new kernel.

    Raises CheckFailed before anything on HOST changes where there is no file at KERNEL, where it is a release rather
    than a test build (kernel_build.is_test_build()), whose routes every check needs, while testloop.deploy() takes a
    release, or where the Pi would not take it (testloop.require_deployable()). Raises CheckFailed where the kernel
    does not go onto HOST once NeXTSTEP is shut down, and where the NeXT does not show its Workspace on it, each after
    keeping the Pi's log and bringing the NeXT back to its Workspace (after_failed_start())."""
    if not os.path.isfile(kernel):
        raise CheckFailed("there is no kernel at %s; nothing on %s changed" % (kernel, host))
    if not kernel_build.is_test_build(testloop.kernel_content(kernel)):
        raise CheckFailed("%s is a release, not a test build (%s), and every check needs a test build's routes; "
                          "nothing on %s changed" % (kernel, testloop.TEST_BUILD_COMMAND, host))
    try:
        testloop.require_deployable(host, kernel)
    except testloop.TestLoopError as refusal:
        raise CheckFailed("%s; nothing on %s changed" % (refusal, host)) from refusal
    note("NeXTSTEP on %s shuts down from its Power panel" % host)
    power_off(host, who)
    extend_lease(host, who)
    note("%s goes onto %s" % (kernel, host))
    try:
        after = testloop.restart_into(host, kernel, testloop.kernel_commit(kernel))
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s did not go onto %s: %s, and no check ran"
                          % (kernel, host, after_failed_start(host, who, KERNEL_STEP, failure))) from failure
    try:
        wait_for_workspace(host, who)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s did not start on %s: %s, and no check ran"
                          % (kernel, host, after_failed_start(host, who, KERNEL_STEP, failure))) from failure
    extend_lease(host, who)
    note("NeXTSTEP on %s settles for %d s" % (host, SETTLE_AFTER_START_SECONDS))
    time.sleep(SETTLE_AFTER_START_SECONDS)
    return after


# The command.

def extend_lease(host, who):
    """Gives WHO's lease of HOST MAX_LEASE_MINUTES more from now. Raises testloop.NoLease where WHO and
    PILOCK_TOKEN no longer hold it."""
    name = pilock.pi_name(testloop.split_port(host)[0])
    token = os.environ.get(pilock.TOKEN_VARIABLE)
    if name is None or not pilock.extend(pilock.LOCK_ROOT, name, who, token, pilock.MAX_LEASE_MINUTES):
        testloop.require_lease(host, who)
        raise testloop.NoLease(testloop.EXIT_NO_LEASE, "the lease of %s could not be extended for %s" % (host, who))


@contextlib.contextmanager
def lease_kept(host, who):
    """Keeps WHO's lease of HOST for as long as the block runs: extends it at once (extend_lease()), and again every
    LEASE_EXTEND_EVERY_SECONDS from a thread of its own until the block ends. Only a block that ends by itself, as a
    wait with a deadline does, belongs in it, since the Pi stays leased for as long as the block runs.

    Raises testloop.NoLease before the block where the lease cannot be extended, and once the block ends where a
    later extension failed, in place of whatever the block raised: a session that lost the Pi stops acting on it."""
    extend_lease(host, who)
    ended = threading.Event()
    lost = []

    def keep():
        """Extends the lease every LEASE_EXTEND_EVERY_SECONDS until ENDED is set, and stops with the reason in LOST
        where it cannot."""
        while not ended.wait(LEASE_EXTEND_EVERY_SECONDS):
            try:
                extend_lease(host, who)
            except (testloop.NoLease, OSError) as refusal:
                lost.append(refusal)
                return

    keeper = threading.Thread(target=keep, name="lease of %s" % host, daemon=True)
    keeper.start()
    try:
        yield
    finally:
        ended.set()
        keeper.join()
        if lost:
            raise lost[0]


def run_check(host, who, name):
    """Runs the check NAME on HOST for WHO. Returns whether it held and the text of its line. Where a check of
    SESSION_CHECKS fails, the text also says where HOST's log since its start is kept and how the NeXT came back to its
    Workspace (after_failed_start()), so a --times run that ends with it leaves the Pi on its Workspace."""
    extend_lease(host, who)
    try:
        if name in SESSION_CHECKS:
            return True, SESSION_CHECKS[name](host, who)
        return True, CHECKS[name](host)
    except testloop.TestLoopError as error:
        return False, "FAILED: %s" % (after_failed_start(host, who, name, error) if name in SESSION_CHECKS else error)


# The checks that need only the Pi, by their name on the command line.
CHECKS = {"cores": check_cores, "menu": check_menu, "drag": check_drag, "load": check_load,
          "scheduler": check_scheduler}
# The checks that need the session as well, by their name on the command line: they shut NeXTSTEP down and start the
# NeXT, extend the lease between their steps and while they wait, and bring the NeXT back to its Workspace for it
# where they fail (run_check()).
SESSION_CHECKS = {"restart": check_restart, "start": check_start}


def chosen_checks(names):
    """The checks NAMES asks for in the order of ALL_CHECKS, DEFAULT_CHECKS for none, or None where
    one of NAMES is not a check."""
    if not names:
        return list(DEFAULT_CHECKS)
    if any(name not in ALL_CHECKS for name in names):
        return None
    return [name for name in ALL_CHECKS if name in names]


def take_kernel(arguments):
    """ARGUMENTS without KERNEL_OPTION and the FILE after it, and that FILE, None where ARGUMENTS name no kernel; or
    None in place of both where KERNEL_OPTION has no FILE after it or comes more than once."""
    if KERNEL_OPTION not in arguments:
        return list(arguments), None
    index = arguments.index(KERNEL_OPTION)
    rest = arguments[:index] + arguments[index + 2:]
    if index + 1 >= len(arguments) or arguments[index + 1].startswith("-") or KERNEL_OPTION in rest:
        return None
    return rest, arguments[index + 1]


def take_times(arguments):
    """ARGUMENTS without TIMES_OPTION and the number after it, and that number, TIMES_MIN where ARGUMENTS name none; or
    None in place of both where TIMES_OPTION has no whole number of TIMES_MIN or more after it, or comes more than
    once."""
    if TIMES_OPTION not in arguments:
        return list(arguments), TIMES_MIN
    index = arguments.index(TIMES_OPTION)
    rest = arguments[:index] + arguments[index + 2:]
    number = arguments[index + 1] if index + 1 < len(arguments) else ""
    if TIMES_OPTION in rest or not TIMES_PATTERN.fullmatch(number) or int(number) < TIMES_MIN:
        return None
    return rest, int(number)


def usage():
    """Prints the module's docstring and returns EXIT_USAGE."""
    print(__doc__.strip(), file=sys.stderr)
    return EXIT_USAGE


def round_label(number, times):
    """What a line of round NUMBER of TIMES begins its check's name with: `round 3 of 30 `, and nothing where there is
    only one round, so that a single round prints the lines it always printed."""
    return "round %d of %d " % (number, times) if times > TIMES_MIN else ""


def run_round(host, who, names, commit, label):
    """Runs the checks NAMES on HOST for WHO and prints one line each, which begins with HOST, COMMIT and LABEL
    (round_label()). Every check runs, whether or not one before it held. Returns whether all of them held."""
    held = True
    for name in names:
        note("%s%s on %s" % (label, name, host))
        passed, text = run_check(host, who, name)
        held = held and passed
        print("%s %s %s%s: %s" % (host, commit, label, name, text), flush=True)
    return held


def run_rounds(host, who, names, times, commit):
    """Runs the checks NAMES on HOST for WHO in TIMES rounds (run_round()), and stops after the first round in which a
    check did not hold. Where there is more than one round, a last line says how many held and where the run stopped.
    Returns whether every round held."""
    held_rounds = 0
    for number in range(FIRST_ROUND, times + FIRST_ROUND):
        if not run_round(host, who, names, commit, round_label(number, times)):
            break
        held_rounds += 1
    if times > TIMES_MIN:
        print("%s %s rounds: %d of %d held%s" % (host, commit, held_rounds, times,
                                                 "" if held_rounds == times
                                                 else ", stopped after round %d" % (held_rounds + FIRST_ROUND)),
              flush=True)
    return held_rounds == times


def main(arguments):
    """Runs the checks ARGUMENTS name on the Pi they name (see the module's docstring), after putting the kernel they
    name on it, as often as they say, and returns the exit code."""
    arguments, who = testloop.take_who(arguments)
    with_kernel_taken = take_kernel(arguments)
    taken = take_times(with_kernel_taken[0]) if with_kernel_taken is not None else None
    if taken is None or not taken[0] or testloop.WHO_OPTION in taken[0]:
        return usage()
    (arguments, times), kernel = taken, with_kernel_taken[1]
    host, names = arguments[0], chosen_checks(arguments[1:])
    if names is None:
        return usage()
    try:
        testloop.require_lease(host, who)
        testloop.LEASES[host] = who
        if kernel is not None:
            extend_lease(host, who)
            put_kernel(host, kernel, who)
        held = run_rounds(host, who, names, times, testloop.status(host).get("commit"))
    except testloop.NoLease as refusal:
        print("checks: %s" % refusal, file=sys.stderr)
        return refusal.exit_code
    except testloop.TestLoopError as error:
        print("checks: %s" % error, file=sys.stderr)
        return EXIT_FAILED
    finally:
        testloop.LEASES.pop(host, None)
    return EXIT_OK if held else EXIT_FAILED


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""Checks the NeXT running on a leased test Pi and prints one line a check,
after each start of a series where one is asked for.

    checks.py HOST [--kernel FILE] [--starts N] [CHECK...] --who NAME

Without a CHECK it runs cores, menu, info-lamps, drag, load, window and scheduler, in that
order. network, usb, tone, admin-password, menu-keys, boink, card-hold, log-hold, listed-files,
machine-roms, restart, restart-sign-in, address, panel-place, utcp, wifi, arm-boost, cpu-clock, terminal,
software-download, system-fetch, first-start, held-restore, admin-client, kiosk-stop, poweroff and start-guard
run only where they are named:
network and usb are for a start (--starts), tone plays two tones through the Pi's sound,
admin-password changes the admin's password for a while, menu-keys changes and
saves a value of each panel of the Control Board for a while, boink runs BackSpace's
Boink for BOINK_SECONDS, card-hold has the
emulator's core hold the card for seconds at a time, log-hold has the core that
writes the log file wait for seconds at a time while the profiler records, listed-files rewrites the
files the admin uploads and puts them back, machine-roms changes the machine in
previous.cfg, which starts the NeXT again, puts the file back and starts the Pi once, restart takes several
minutes, restart-sign-in starts the Pi three times, address changes the settings file and starts the Pi three times,
panel-place moves the Control Board's Startup panel and starts the Pi twice, utcp
turns the admin's UTCP routes off for a while and puts the settings file back,
wifi joins the Wi-Fi network ~/.secrets names and starts the Pi twice,
arm-boost changes config.txt and starts the Pi twice, cpu-clock starts the NeXT
two or three times at other clocks, terminal turns the NeXT's
Ethernet in previous.cfg and starts the Pi twice, software-download fetches
a CD image from archive.org, several hundred MB, and deletes it again,
system-fetch fetches and unpacks a disk system from the first of its sources, starts the NeXT
from it, and deletes it again, first-start has the Pi fetch OPENSTEP 4.2 and NeXTSTEP 3.3 as a new card's first
start does, starts the NeXT from each to its Welcome panel, which asks for a language and a keyboard, and deletes them
again, held-restore writes a test disk, backs it up and
asks to remove it during the backup, restores it twice and puts its disk into a drive, admin-client removes the admin's password, starts
the NeXT again and locks this Mac out of the admin for five minutes, kiosk-stop
shuts NeXTSTEP down and starts the NeXT twice, poweroff switches the Pi off,
which somebody at the Pi has to switch on again by hand, and start-guard starts
the Pi up to four times and leaves its admin off for five minutes.

    network    the log since the Pi's start holding the line that says the Pi
               answers to its name and the line that says its clock is set
               from NTP; it runs first, as it waits for lines of the start
    usb        every USB transfer error and every request a USB hub could
               not make on one of its ports in the log since the Pi's start,
               counted and quoted; it holds wherever the log can be read, as
               a Pi that halts at one fails the network check before it
    cores      the cores' load from the admin's activity stream, and
               NeXTSTEP's speed and the i860's share over the same time, with
               NeXTSTEP as it is; the core that writes the log file has
               CARD_CORE_RESTING_LOAD_MAX at most
    menu       the cores' load with the Control Board open, and after it closed;
               then its Cooling panel, which only a board with a fan
               connector shows, by the model /api/status names: there Fan
               and that mode's first temperature turned one step and back,
               each read back from the settings file; on any other board the
               same keys leave fan as it was; the Pi's own settings file is
               then put back, also where a step failed
    info-lamps the Control Board's Info panel opened: each core's row of lamps
               lighting the share the activity stream measured, within
               CORE_LAMPS_SLACK lamps, the load chart's newest column lit, and
               the panel changed between two pictures
               INFO_PICTURES_APART_SECONDS apart
    tone       the Control Board's Sound panel's Play NeXT Tone and Play Test Tone,
               each pressed with Space and the pointer moved at once, with the
               output the sound plays on, the pixels that changed in a
               picture taken while the tone played, which have to be some, and
               the seconds from Space to that picture, which have to lie
               within the tone's length
    admin-password
               the Control Board's Administration panel: two entries that differ
               show "Passwords do not match." and keep the password and the
               session; a new password drawn in memory shows "Password
               changed.", ends the session from before, refuses the Pi's own
               password and signs in; the Pi's own password is then set back
               over HTTP, also where a step failed
    menu-keys  every entry of the Control Board with the keyboard alone: a value
               of each panel, Disks, Machine, Startup, Display, Sound, Network
               and Administration, changed with Tab, Shift-Tab, Space and the
               arrows, read back from the settings file or previous.cfg, and
               turned back the same way, or the floppy's Write Protected seen
               turning in the picture where no floppy drive is connected;
               Info and the questions of Restart NeXT, Restart Previously and
               Power Off shown with Return and left with Escape; Startup and
               Machine open at once, each brought to the front by a click on
               its entry or into it behind the other, that first click doing
               nothing else, and the key window closed by Escape and by its
               close button, the other then the key window with its entry
               lit; F10 taking the keys from Startup to the menu and back,
               and F10, Up and Return opening the Machine panel over it with
               the keyboard alone; and Hide closing the menu, with the Pi and the NeXT not
               started again;
               both files are then put back where a save wrote them otherwise,
               also where a step failed
    drag       a File Viewer clicked to the front and dragged by its title
               bar, compared pixel for pixel with itself before the drag, and
               dragged back to where it was, with where it came back to
    load       the File Viewer dragged to and fro for LOAD_SECONDS, a mouse
               move every LOAD_PACE_SECONDS, with the window's size, the
               moves a second, the cores' load meanwhile, and NeXTSTEP's
               speed and the i860's share over exactly the drag
    boink      BackSpace.app opened from the Demos folder on the File
               Viewer's shelf with the Workspace's File > Open, its last
               module running, Boink on the test Pis, the screen changing
               while it runs, for BOINK_SECONDS: the cores' load meanwhile,
               and NeXTSTEP's speed and the i860's share; BackSpace is then
               quit with Command-Q and the Workspace's File menu closed again;
               the log's speed lines and pauses of that time hold the gaps
               between frames and ticks
    window     the window the admin offers a new TCP connection once it has
               answered a request on it, which has to hold WINDOW_BYTES_MIN
               bytes or more, read from the Mac's side of the connection with
               macOS's TCP_CONNECTION_INFO
    card-hold  the Pi pinged from the Mac every PING_INTERVAL_SECONDS while
               the emulator's core holds the card CARD_HOLD_ROUNDS times for
               CARD_HOLD_MS, each hold counted once a read of config.txt
               right after it waited for most of it; the longest gap between
               two replies over the holds has to stay under REPLY_GAP_MS_MAX,
               with no ping lost
    log-hold   the profiler recording while the core that writes the log file
               waits LOG_HOLD_ROUNDS times for LOG_HOLD_MS, each hold taken
               once a line is logged after it, with one more request after
               the last that the route has to accept, which proves the last
               hold was taken; the longest gap between two begins of the
               NeXT frame mark in the recording has to stay under
               FRAME_GAP_MS_MAX
    listed-files
               the admin's list of files: a download without a session
               refused, every file on the card downloaded under its name, the
               settings, the emulator's configuration, the saved
               configurations and the Wi-Fi settings each uploaded with an
               empty line added, read back, and put back byte for byte, also
               where a step failed, an empty and an oversized upload of the
               settings refused, and the password file, the kernels, a way out
               of the list and an upload of the ROM or a log refused with 404;
               it never prints a file's bytes
    machine-roms
               a machine change through the admin: previous.cfg holds ROM keys
               before it and none after it, as the Python admin leaves it, and
               NeXTSTEP shut down and the NeXT back at its Workspace as the
               new machine; the Pi's own previous.cfg is then put back byte
               for byte, also where a step failed, and the Pi started again
               with it
    restart    NeXTSTEP shut down from its Power panel and the NeXT switched
               on again, with the seconds each step took
    restart-sign-in
               a browser signed in to the admin and the Pi restarted three
               times by Previously, each from the Workspace: Restart
               Previously in the Control Board, which the status has to announce
               while NeXTSTEP shuts down, Restart Previously in the Control Board
               the Switched Off message opens once NeXTSTEP switched the NeXT
               off from its Power panel, and the page's
               Raspberry Pi window (/api/pi/reboot); each time every status
               the browser asks for has to answer it signed in until the new
               boot does, the log has to say the restart kept the sessions
               and the new start took as many back, and the Workspace and the
               activity stream have to come back; the browser then signs out
    address    the admin's address at each start: with admin_address=1 in
               the settings file the Pi starts again and posts an admin
               notification, with admin_address=0 it posts none; the Pi's own
               settings file is then put back and the Pi started again, also
               where a step failed; it needs a Pi whose admin has a password
    panel-place
               the Control Board's Startup panel dragged by its title bar, which
               has to move, stay inside the picture and be the same pixel for
               pixel, saved as panel_startup_at once the menu closes, and
               opened there again after the Pi started again; the Pi's own
               settings file is then put back and the Pi started again, after
               which the panel has to open where it first was, also where a
               step failed
    utcp       the Control Board's Administration panel's switch UTCP, turned off
               and on again while the menu shows: with it off the structured
               state is refused with utcp.unavailable and the setup still
               answers, with it on the structured state answers again; the
               Pi's own settings file is then put back, and the Pi started
               again only where a step failed
    wifi       the Control Board's Network panel: Connection Wi-Fi chosen and the
               network ~/.secrets names typed into Name and Password (SSID and
               WIFI_PW), with Country left as the Pi has it, the Wi-Fi file
               and the settings read back, which have to hold them,
               and the Pi started again, whose network has to come up on
               Wi-Fi and whose Scan has to find a network; the Pi's own
               settings and Wi-Fi file are then put back, the Wi-Fi file
               read back, which has to be gone where the card had none and
               the same bytes otherwise, and the Pi started
               again, also where a step failed; HOST has to be the Pi's .local
               name, and the password is never printed; every answer's
               timing, piece by piece, and the Pi's log lines for an answer
               cut short go into answers.txt in the check's folder
    arm-boost  the Control Board's Machine panel's switch ARM at 1800 MHz, turned
               off and on again, each time with config.txt read back, which
               has to say arm_boost=0 and then be as it was, and the Pi started
               again; the ARM's clock logged at each start, whose highest has
               to lie lower with arm_boost=0; config.txt is put back where a
               step failed; it needs a board that boosts
    cpu-clock  the Control Board's Machine panel's CPU Clock slider taken with the
               keyboard to Original, to its highest step and back to
               Original, with Variable Speed switched off in previous.cfg
               first where it is on; each change starts the NeXT again, and
               nCpuFreq in previous.cfg and the m68k's clock in the state
               have to be the same, the machine's own at Original and higher
               at the highest step; previous.cfg is then put back byte for
               byte and the Pi started with it, also where a step failed
    terminal   the admin's Terminal, a Telnet session to the NeXT over SLiRP,
               with the NeXT's Ethernet as previous.cfg has it and then turned
               the other way: with it on, another page's Terminal and a
               second one at once are refused, and one signs in as me, runs a
               command, reports its size before and after a resize, and closes
               with 1001 on logout, and one whose session signs out closes
               with 1008 within a second; with it off, the status offers none and
               the route answers request.not-found; previous.cfg is then put
               back and the Pi started with it, also where a step failed
    software-download
               the admin's software routes: archive.org's NeXTSTEP 3.3
               Developer CD looked up, whose answer has to name it with the
               catalog's size and digest, and the smallest disc of the
               catalog not on the card yet downloaded, or the looked-up one
               added and downloaded where there is none, which has to end
               with download.finished, the admin's own check of its size and
               digest, and show in the Discs folder with its size; added
               entries are then taken out and the catalog and previous.cfg
               compared with how they were, and the image downloaded deleted
               through the test build's route, also where a step failed
    system-fetch
               the admin's setup: the smallest disk system not on the card
               fetched from archive.org and unpacked, which has to end ok
               with its disk on the card; where PRVSLY_SYSTEM_DISKS names a
               folder of the systems' disks, the disk read back from the card
               has to have the SHA-1 of the one of its name there, and the line
               says where none was compared; the NeXT is then shut down and started
               from it, which has to show its Workspace; previous.cfg is then
               written back, the Pi restarted to its Workspace and the disk
               deleted through the test build's route, also where a step
               failed; it changes nothing where a job runs or the card has
               too little room
    first-start
               a card's first start, for OPENSTEP 4.2 and NeXTSTEP 3.3 each
               where its disk is not on the card: the system named through the
               test build's route, NeXTSTEP shut down and the Pi restarted,
               which has to wait in the first start's dialog, whose screen is
               kept, fetch the system, which has to end ok, and show the
               Workspace of the system's disk, with the log's lines of the
               disk put on the card and the machine set for it; the name is
               then removed, previous.cfg written back, the Pi restarted to its
               Workspace and the disk deleted, also where a step failed; a
               system whose disk is on the card is left out
    held-restore
               a test disk written under the name of the smallest system not
               on the card, backed up and restored, which have to end ok; while
               the backup has the disk open, a removal of the disk has to be
               refused with test.system-not-removed and logged as "Not removing
               ...: it is open"; the disk is then restored again while the emulator's core holds the card and the
               disk goes into the NeXT's first drive, which has to fail with
               setup.machine-is-running and log that the copy was not put in
               place; the disk is then taken out of the drive, previous.cfg
               written back byte for byte, and the copy and the test disk
               deleted, also where a step failed, and the disks and copies the
               File Viewer shows have to be as they were; it changes nothing
               where a job runs or every system's disk is on the card
    admin-client
               tests/admin/client_test.py with --operate, --requests 1000
               and --interface against the Pi as a new owner: the Pi started
               again, its password file removed through the test build's
               route, and the claim code its screen shows handed to
               client_test.py, which has to count no failure; the shared test
               password is then given back, after client_test.py's lockout
               of this Mac where the Pi has a password, also where a step
               failed, and has to sign in, and the NeXT has to show its
               Workspace
    kiosk-stop the admin's POST /api/kiosk/restart, then, with the
               Workspace back and a text cursor blinking on it, its POST
               /api/kiosk/stop, which has to be answered before the NeXT is
               kBootedAfterSeconds old, so the power key went in once the
               Workspace showed; POST /api/kiosk/start then brings the
               Workspace back, also where the stop failed
    poweroff   the admin's POST /api/pi/poweroff with the NeXT at its
               Workspace: the answer has to say that NeXTSTEP has gone and
               the Pi switches off, the Pi has to go silent and stay so for
               longer than a restart takes, and once somebody restored its
               power by hand, which it waits two hours for, its log has to
               show that the client took the answer before the kernel
               switched the Pi off, and the Workspace has to show again
    start-guard
               the admin's start counter on a test build: the Pi restarted
               with the count kept, each time from its Workspace, until the
               count reaches kStartsLimit, the count one higher at every
               restart; the Pi then has to stay silent for kProofSeconds or
               longer, as its admin is left off, and answer again with a new
               boot, its log of that boot has to say that the admin was left
               off, that the count was cleared after kProofSeconds and that
               the test build restarted the Pi, and the Workspace has to show
               again
    scheduler  the yields, sleeps and waits for a set event Circle's
               scheduler took from a core other than 0 since the Pi started,
               which have to be none, with the first of them as the Pi's log
               names it; it runs last, so it counts what the checks before it
               caused

The speed and the i860's share come from two readings of the admin's
structured state (testloop.system_state()), one before and one after, worked
out as the log's speed line works them out over its ten seconds
(shares_between()), and are printed as that line prints them:
`speed 59%, i860 57%`. The menu check reads from the same state whether the
menu shows, and the scheduler check reads its count there.

With --kernel, the kernel FILE goes onto the Pi first: NeXTSTEP is shut down
from its Power panel, the kernel is put on the card, the Pi is restarted into
it (testloop.restart()). The checks begin once its Workspace shows, or, where
one of them reads NeXTSTEP (QUIET_CHECKS), once NeXTSTEP has run at full
speed for QUIET_SECONDS (wait_for_quiet()). A FILE that is a release rather
than a test build (kernel_build.is_test_build()), as every check needs a test
build's routes, and a FILE the Pi would not take, one built from uncommitted
changes or not named as the kernel the Pi's firmware loads
(testloop.require_deployable()), are refused before anything on the Pi
changes. The kernel goes onto the Pi as one request, and where that takes longer than its size needs at
UPLOAD_BYTES_PER_SECOND_MIN, and at least UPLOAD_SECONDS_MIN (upload_seconds_max()), the start fails after its line,
with the Pi running the kernel, and no check runs.

With --starts N, the Pi is started N times, and the checks run after each
start. The first start puts FILE on the Pi where --kernel names one; every
other start shuts NeXTSTEP down and restarts the Pi into the kernel on its
card, which has to report the same commit each time, so the kernel goes over
the network once. The series stops after the first start whose checks did
not all hold, and at a start that fails. Each start prints a line with the
seconds of its steps: `next4 abc1234 start 3/30: shutdown 39 s, restart 21 s,
Workspace 87 s, quiet 41 s`, with the upload's seconds after the shutdown
where the start puts the kernel on, and the wait for quiet only where a check
that reads NeXTSTEP follows.

A start and the restart check wait on the admin's stream of state events
(events.wait_for_state()), whose states say whether the NeXT runs, the dialog
Previous waits in, and what NeXTSTEP shows (testloop.SCREEN_MEMBER): the Power
panel, the Workspace, or something else. A wait for the Workspace asks for a
NeXT that runs with the Workspace as the active application. A stream that
cannot be opened, as after the Pi's restart, is opened again until the wait's
time is up. While a wait runs, the lease is extended every
LEASE_EXTEND_EVERY_SECONDS, so a wait as long as the lease ends with its
result before tests/pi/pilock.py run stops the command. The menu, tone,
admin-password and menu-keys checks wait on the same stream for the Control Board to
show and to close (MENU_MEMBER), which takes a few minutes at most and extends
no lease. The tone, admin-password, menu-keys, drag and load checks look at
screenshots.

Each check's line begins with HOST, the commit of the kernel the Pi runs and
the check's name. The drag and load checks need the Workspace with a File Viewer
on it, the first window whose title bar is found from the top of the screen.
Every picture is compared with ImageMagick (`magick`), which has to be on the
PATH. The power key is pressed once to open the Power panel and never again
while NeXTSTEP takes its time (#210).

Where the restart check or a start fails, as where the kernel does not go
onto the Pi, the Pi does not come back, or NeXTSTEP does not show its
Workspace, the Pi's log since its start is kept in a file and the NeXT is
brought back to its Workspace: the admin's native restart_next switches on a
NeXT that is switched off, as the power key does not switch it on from
Previously's Switched Off panel, and starts one that hangs. The failure names
the file and says how the NeXT came back, so a series that stops there leaves
the Pi on its Workspace, and no check runs after a failed start.

The command runs only for the session NAME and the lease token in
PILOCK_TOKEN that hold the Pi's lease (tests/pi/pilock.py), and gives the
lease MAX_LEASE_MINUTES more before each start, each check and each step of
a start or of restart, and every LEASE_EXTEND_EVERY_SECONDS while it waits on
the stream of state events, so a series runs under one `pilock.py run`. It
exits with EXIT_OK where every check held, EXIT_FAILED where one did not or a
start failed, and with testloop.py's codes for a missing lease or a wrong
command line.
"""

import collections
import contextlib
import datetime
import hashlib
import http
import json
import math
import os
import re
import secrets
import shlex
import shutil
import socket
import statistics
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request

import events
import pilock
import profiler
import profiler_recording
import reboot_response
import screens
import terminal_client
import testloop

import kernel_build  # scripts/build, on the path testloop.py puts it on: a test build told as check_card.py tells it
import kit_meters  # scripts/build as well: the numbers the kit's lamps are drawn by

# tests/admin, where client_test.py is, which the admin-client check runs and whose passwords it gives back.
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, "admin"))
import client_test  # noqa: E402 - importable only once the line above has put tests/admin on the path

# The checks by their name on the command line, in the order they run. network is the first, as it waits for lines
# the start logs, usb follows it, as it reads lines of the start that come before them, and scheduler is the last, as
# its count holds what every check before it caused, a restart included.
ALL_CHECKS = ("network", "usb", "cores", "menu", "info-lamps", "tone", "admin-password", "menu-keys", "drag", "load", "boink", "window", "card-hold",
              "log-hold", "listed-files", "machine-roms", "restart", "restart-sign-in", "address", "panel-place", "utcp",
              "wifi", "arm-boost", "cpu-clock", "terminal",
              "software-download", "system-fetch", "first-start", "held-restore", "admin-client", "kiosk-stop", "poweroff", "start-guard",
              "scheduler")
# The checks that run where none is named: all but network, usb, tone, admin-password, menu-keys, boink, card-hold, log-hold, listed-files,
# machine-roms, restart, restart-sign-in, address, panel-place, utcp, wifi, arm-boost, cpu-clock, terminal, software-download,
# system-fetch, first-start, held-restore,
# admin-client, kiosk-stop, poweroff and start-guard. tone plays sound on the Pi, admin-password changes the admin's password for a while,
# menu-keys changes and saves a value of each panel of the Control Board for a while, boink runs a demo for two minutes,
# card-hold has the emulator's core hold
# the card for seconds while it pings the Pi, log-hold has the core that writes the log file wait for seconds while the
# profiler records, listed-files rewrites the files the admin uploads and puts them back,
# machine-roms changes the machine in previous.cfg, which starts the NeXT again, puts the file back and starts the Pi
# once, restart-sign-in starts the Pi three times,
# address changes the settings file and starts
# the Pi three times, panel-place moves the Control Board's Startup panel and starts the Pi twice, utcp turns the UTCP routes off for a while, wifi joins the Wi-Fi network ~/.secrets names and starts the Pi twice, arm-boost changes config.txt and starts the Pi twice,
# cpu-clock starts the NeXT two or three times at other clocks, terminal turns the NeXT's Ethernet in previous.cfg and starts the Pi twice, software-download fetches a CD image of
# several hundred MB from archive.org, system-fetch fetches a disk system from there and starts the NeXT from it,
# first-start has the Pi fetch two systems as a new card's first start and starts the NeXT from each,
# held-restore writes a test disk, copies it and puts it into a drive, admin-client removes the admin's password, starts the NeXT again and locks this Mac out of the admin for five
# minutes, kiosk-stop starts the NeXT twice, poweroff switches the Pi off until its power is restored by hand, and
# start-guard starts the Pi up to four times and leaves its admin off for five minutes, so each runs only where
# somebody asks for it.
DEFAULT_CHECKS = ("cores", "menu", "info-lamps", "drag", "load", "window", "scheduler")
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
# The header that numbers the Pi's cores, relative to the repository's root, and the name there of the core that
# writes the log file and runs the card's calls (kCardCore in boards/raspberry-pi/circle/pi_cores.hpp). card_core()
# reads it, so the cores check looks at the core a kernel built from this tree gives that work.
CORES_HEADER = os.path.join("boards", "raspberry-pi", "circle", "pi_cores.hpp")
CARD_CORE_NAME = "kCardCore"
# The most load in percent the card core (CARD_CORE_NAME) may have in the cores check, with NeXTSTEP at rest: `20`.
# It wakes for a line of the log, a sync of the file, a card call or a job of the work queue, and waits for the next
# event between them. A card core that ends each of its waits at once by its own look at the log showed 74.9 % on a
# Pi 5 (#576).
CARD_CORE_RESTING_LOAD_MAX = 20.0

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
# Whether the Control Board shows, true or false, in the structured state and in each state event (events.MENU_MEMBER).
# Previous's members, which say whether the NeXT runs, how often it started and the dialog it waits in, are testloop's
# (testloop.PREVIOUS_MEMBER), as testloop.deploy() reads them too.
MENU_MEMBER = events.MENU_MEMBER
# The notifications posted since the Pi started, an object of counts by kind, and in it the admin's: its address at
# the start and its claim code (WriteSystemState() in interface/admin-utcp/system_state.cpp, from
# machine::NotificationsPosted() in emulator/previous/machine/state.hpp).
NOTIFICATIONS_MEMBER = "notifications"
ADMIN_NOTIFICATIONS_MEMBER = "admin"
# The admin's route of the settings file, previously.cfg: GET downloads it and POST replaces it (kEntrySettings in
# interface/admin-listed-files/listed_files.hpp). The kernel reads it as it starts.
SETTINGS_ROUTE = "/api/file/settings"
# The machine configuration, Previous's `previous.cfg`, as a listed file (kEntryEmulatorConfig in
# interface/admin-listed-files/listed_files.hpp): GET reads it, POST writes it.
EMULATOR_CONFIG_ROUTE = "/api/file/emulator-config"
# The two files by the names a check's line gives them: the settings file and the machine configuration.
SETTINGS_NAME = "previously.cfg"
EMULATOR_CONFIG_NAME = "previous.cfg"
# The reason every UTCP route gives while the `utcp` setting is off (kReasonUtcpUnavailable in
# interface/admin-utcp/json_response.hpp): `utcp.unavailable`.
UTCP_UNAVAILABLE_REASON = "utcp.unavailable"
# The setting of the admin's address at each start (PRVSLY_SETTING_ADMIN_ADDRESS in core/settings/settings.h), and
# its two values, PRVSLY_SWITCH_ON and PRVSLY_SWITCH_OFF.
ADDRESS_SETTING = "admin_address"
SETTING_ON = "1"
SETTING_OFF = "0"
# What parts a key from its value in a line of the settings file, and what ends a line the check adds, as the kernel
# writes the file (WriteSettingsFile() in core/settings/settings_table.hpp); a line read may end in either of LINE_ENDS.
SETTING_SEPARATOR = b"="
SETTINGS_LINE_END = b"\r\n"
LINE_ENDS = (b"\n", b"\r")
# How long the address check waits for the admin's notification once the Pi's network is up, in seconds: `5`. The
# kernel reads ADDRESS_SETTING once a second until the address is shown (core/settings/settings.h), so this is five
# readings, and with the setting off the window in which none may come.
ADDRESS_WAIT_SECONDS = 5
# The admin's route of the Wi-Fi file, wpa_supplicant.conf: GET downloads it and answers 404 with
# testloop.REASON_FILE_UNAVAILABLE where the card has none, and POST replaces it (kEntryWifi in
# interface/admin-listed-files/listed_files.hpp). The kernel reads it as it starts (JoinWifi() in
# boards/raspberry-pi/network/link.cpp).
WIFI_ROUTE = "/api/file/wifi"
# The test build's route that removes the Wi-Fi file (kPathRemoveWifi in interface/admin-test/test_routes.cpp), which
# puts a card back that had none.
REMOVE_WIFI_ROUTE = "/api/test/remove-wifi"
# The setting of the Pi's network (PRVSLY_SETTING_NETWORK in core/settings/settings.h), and its value for Wi-Fi,
# PRVSLY_NETWORK_WIFI, which the Network panel's Connection Wi-Fi writes as the menu closes.
NETWORK_SETTING = "network"
WIFI_NETWORK = "wifi"
# The file on the Mac whose lines name the Wi-Fi network the wifi check joins, as `KEY=value` or `export KEY=value`
# lines of a shell's environment file. The check reads only the two keys of WIFI_SECRET_KEYS from it, parses each value
# as the shell quotes it (shlex) and runs nothing of the file; neither value ever shows in a line or a failure.
SECRETS_FILE = os.path.join(os.path.expanduser("~"), ".secrets")
# The keys of SECRETS_FILE the wifi check reads, by the Network panel's entry each value goes into: `SSID` for Name and
# `WIFI_PW` for Password. The check types exactly these entries (keys_to_join()).
WIFI_SECRET_KEYS = {"name": "SSID", "password": "WIFI_PW"}
# A line of SECRETS_FILE that sets a key: an optional `export`, the key, `=`, and its value as the shell quotes it.
SECRET_LINE = re.compile(r"^\s*(?:export\s+)?([A-Za-z_][A-Za-z0-9_]*)=(.*)$")
# The Network panel's entries, in the order Return walks them: Name, Country and Password (kWifi in
# interface/f12/menu_structure.cpp). Return in an entry goes on to the next and changes nothing (MenuInput::ControlKey()
# in interface/f12/menu_input.cpp), so the check walks past Country and leaves it as the Pi has it.
WIFI_ENTRY_ORDER = ("name", "country", "password")
# The country the Pi takes where its card has no Wi-Fi file or the file no `country` line: `US` (kWifiCountryDefault
# in core/network/wifi_config.hpp). The Network panel shows it in Country, and the menu writes it into the Wi-Fi file.
WIFI_COUNTRY_DEFAULT = "US"
# A `country` line of the Wi-Fi file with the value it holds; the last one counts (ParseWifiConfig() in
# core/network/wifi_config.cpp).
WIFI_COUNTRY_LINE = re.compile(r"^\s*country=(\S*)\s*$", re.MULTILINE)
# The Rights that choose Connection Wi-Fi, the last of Off, Ethernet and Wi-Fi (kConnections there), from either of the
# others: `2`. A Right past the last option keeps it (Choose() in interface/f12/menu_input.cpp).
WIFI_RIGHTS = 2
# How long the wifi check waits for the Wi-Fi file and the settings file the menu writes as it closes, in seconds:
# `10`. The menu writes both as it closes (Finish() in interface/f12/front/menu_front.cpp), which the state events may
# report before the files are on the card.
WIFI_WRITE_WAIT_SECONDS = 10
# The longest name a Wi-Fi network has, in bytes: `32` (kSsidBytesMax in core/network/wifi_config.hpp).
WIFI_NAME_BYTES_MAX = 32
# The shortest and the longest WPA password, in bytes: `8` and `63` (WifiConfigFault() there). The check joins a
# secure network, so it takes no empty password.
WIFI_PASSWORD_BYTES_MIN = 8
WIFI_PASSWORD_BYTES_MAX = 63
# The characters the Wi-Fi file quotes a name and a password with, and escapes in them (AppendQuoted() in
# core/network/wifi_config.cpp); the check takes a network without them, so each line it reads back is the typed text
# in quotes.
WIFI_QUOTED_CHARACTERS = ('"', "\\")
# The lines the Wi-Fi file holds for the country, the name and the password, each without the tab before it
# (FormatWifiConfig() there).
WIFI_COUNTRY_LINE_FORMAT = "country=%s"
WIFI_NAME_LINE_FORMAT = 'ssid="%s"'
WIFI_PASSWORD_LINE_FORMAT = 'psk="%s"'
# How the host the wifi check runs against ends: the Pi's name as it answers to it on the local network
# (responder.cpp). The Pi takes another address on Wi-Fi than on Ethernet, and only its .local name follows it there.
LOCAL_SUFFIX = ".local"
# The line the network logs once Wi-Fi joins the network the Wi-Fi file names, and the line it logs where the card has
# no Wi-Fi file, which begins the same (JoinWifi() in boards/raspberry-pi/network/link.cpp).
WIFI_JOINED_PATTERN = re.compile(r"Wi-Fi started\s*$", re.MULTILINE)
WIFI_SCAN_ONLY_MARK = "Wi-Fi started for scanning only"
# The line a Wi-Fi scan logs with the networks it found (ScanWifi() there).
WIFI_SCAN_PATTERN = re.compile(r"Wi-Fi scan found (\d+) networks")
# How long the wifi check waits for its scan's line after Space on Scan, in seconds: `30`. The scan listens for 4 s
# (kScanMs there), and the menu runs it in its own loop.
WIFI_SCAN_WAIT_SECONDS = 30
# The name of the wifi check, as the folder that keeps its pictures names it (FOLDER_PREFIX_FORMAT): `wifi`.
WIFI_STEP = "wifi"
# The pictures of the Network panel the wifi check keeps: on Ethernet before, on Wi-Fi after the start, and after Scan.
ETHERNET_PICTURE_FILE = "network-ethernet.ppm"
WIFI_PICTURE_FILE = "network-wifi.ppm"
# The picture of the panel once Scan has found its networks, which the Wi-Fi list shows: `network-scanned.ppm`.
SCANNED_PICTURE_FILE = "network-scanned.ppm"
# The file in the wifi check's folder that holds the record of every answer the Pi gave the check
# (testloop.AnswerRecord), followed by the lines of the Pi's log since the check began that say an answer was cut
# short (kept_answers()): `answers.txt`.
ANSWERS_FILE = "answers.txt"
# The file that defines the words the Pi's log line for an answer cut short holds after the request's line, relative to
# the repository's root, and the constant that holds them (kCutBefore in WriteCutLine() there), which cut_short_mark()
# reads, so the check looks for the words the admin writes.
CUT_SOURCE_FILE = os.path.join("interface", "admin-frame", "request_log.cpp")
CUT_MARK_CONSTANT = "kCutBefore"
# The fan's settings the menu check turns in the Control Board's Cooling panel (core/settings/settings.h): how the fan
# runs, PRVSLY_SETTING_FAN, with its two values PRVSLY_FAN_HOLD, the default, and PRVSLY_FAN_ON_OFF. The older
# PRVSLY_FAN_INTERVAL reads as FAN_ON_OFF, and PRVSLY_FAN_CONTINUOUS and any other value as FAN_HOLD (ReadFanSetting()
# in core/cooling/fan_policy.cpp).
FAN_SETTING = "fan"
FAN_HOLD = "hold"
FAN_ON_OFF = "onoff"
FAN_INTERVAL = "interval"
FAN_CONTINUOUS = "continuous"
# The temperature FAN_HOLD holds, PRVSLY_SETTING_FAN_TARGET, and the one FAN_ON_OFF switches the fan on at,
# PRVSLY_SETTING_FAN_ON_TEMP, each in whole degrees Celsius from PRVSLY_FAN_TEMP_MIN, `40`, to PRVSLY_FAN_TEMP_MAX,
# `80`, in steps of PRVSLY_FAN_TEMP_STEP, `5`. For none or any other value the target is
# PRVSLY_SETTING_FAN_TARGET_DEFAULT, `55`, or the switch-on temperature where the fan is FAN_CONTINUOUS, and the
# switch-on temperature PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT, `60` (ReadFanSetting() there). Each slider shows a value
# between two steps at the nearer one (FanTempChoice() in interface/f12/menu_settings.cpp).
FAN_TARGET_SETTING = "fan_target"
FAN_ON_TEMP_SETTING = "fan_on_temp"
FAN_TEMP_MIN = 40
FAN_TEMP_MAX = 80
FAN_TEMP_STEP = 5
FAN_TARGET_DEFAULT = 55
FAN_ON_TEMP_DEFAULT = 60
# The sliders each mode makes usable in the Cooling panel, which Tab passes through after the radio buttons Fan and
# then wraps to them (kFan in interface/f12/menu_structure.cpp, FocusableOf() in interface/f12/menu_input.cpp): the
# target for FAN_HOLD, On and Off for FAN_ON_OFF.
FAN_SLIDERS = {FAN_HOLD: 1, FAN_ON_OFF: 2}
# The kernel's object, and in it the yields, sleeps and waits for a set event Circle's scheduler took from a core other
# than 0 since the Pi started (WriteSystemState() in interface/admin-utcp/system_state.cpp, from
# CScheduler::GetSecondaryCoreCalls() in the Circle fork). The scheduler switches tasks for core 0 alone, so each of
# them is a fault in the kernel.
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
# The time from one of the load check's mouse requests to the next, in seconds: `0.1`, ten moves a second. NeXTSTEP
# draws the File Viewer anew for each move, so its speed during the drag depends on the moves it gets a second: on
# next4 with main of 2026-11-19 it ran at 45% with ten a second and at 35% with 11.7. The load check therefore sends
# its requests at this pace however long the admin takes to answer them (Pace), and every kernel gets the same drag.
# During the drag the admin answered in 50 ms with that kernel and in 85 ms with the one of 2026-11-14, in the median,
# so both keep the pace.
LOAD_PACE_SECONDS = 0.1

# How long the boink check lets BackSpace's Boink run, in seconds: `120`, twelve of the log's speed lines.
BOINK_SECONDS = 120
# Where the boink check clicks the Demos folder, the third icon of the shelf on the test Pis' NeXTSTEP, in pixels from
# the File Viewer's title bar's left end and top (title_bar()). The first click brings the viewer to the front, the
# second opens the folder.
DEMOS_SHELF_OFFSET = (251, 53)
# What the boink check types into the File Viewer once it shows /NextDeveloper/Demos, which selects BackSpace.app
# however many applications that folder holds: its name.
BACKSPACE_NAME = "BackSpace"
# How long the boink check waits for the typed name to select BackSpace.app, in seconds: `60`, as a screenshot of a
# slow NeXT takes up to a minute (#205). The Workspace shows the selection 0.4 to 1.3 s after the name on next4, and
# File > Open asked before that opens nothing (#750).
SELECTION_WAIT_SECONDS = 60
# The Workspace's main menu stands in the top left corner, and its File item opens a submenu to its right whose first
# item is Open, in pixels on the screen.
WORKSPACE_FILE_ITEM = (30, 51)
FILE_OPEN_ITEM = (120, 31)
# How long BackSpace has to open its window and start Boink, and to quit, in seconds: `15`.
BACKSPACE_START_SECONDS = 15
# The key that is NeXTSTEP's Command, the left GUI key (kNextLeftCommand in emulator/previous/input/key_codes.cpp), and
# Q, which with it quits the active application.
USAGE_LEFT_GUI = 0xE3
QUIT_LETTER = "q"
# Where the File submenu's black title bar stands while the submenu shows, in pixels on the screen: row `10`, from
# column `130` to `200`, right of its title "File" and of the main menu, which ends at column 92.
FILE_MENU_TITLE_ROW = 10
FILE_MENU_TITLE_COLUMNS = (130, 200)

# The fewest bytes the window the admin offers a connection may hold: `262144`, 256 KiB. The Pi's stack offers 180
# segments of 1460 bytes, 262,800, with window scaling, which macOS asks for on every connection
# (kTcpReceiveWindowSegments in boards/raspberry-pi/network/link.cpp); the window the check reads is that less the
# request the admin has not taken yet, rounded down to the scale's steps of 8 bytes. Circle's tasks acknowledge what
# arrived each time they run on core 0, once after each of its interrupts, so an upload gets one window a run, and a
# smaller window makes it slower by its share.
WINDOW_BYTES_MIN = 256 * 1024
# What the window check sends before it reads the window: a request the admin answers. The window of the admin's
# SYN/ACK is never scaled (RFC 7323 section 2.2), so the scaled window arrives only with the admin's next segment.
WINDOW_PROBE_REQUEST = b"GET / HTTP/1.0\r\n\r\n"
# The bytes of the admin's answer the window check reads, as their arrival is all it waits for: `1`.
WINDOW_PROBE_ANSWER_BYTES = 1
# macOS's socket option that gives a TCP connection's state as `struct tcp_connection_info` (TCP_CONNECTION_INFO in
# <netinet/tcp.h>), which Python's socket module names on macOS alone, and None elsewhere; the window check needs it.
CONNECTION_INFO_OPTION = getattr(socket, "TCP_CONNECTION_INFO", None)
# The start of `struct tcp_connection_info` up to the window the peer offers: four bytes of state and window scales,
# then `tcpi_options`, `tcpi_flags`, `tcpi_rto`, `tcpi_maxseg`, `tcpi_snd_ssthresh`, `tcpi_snd_cwnd` and
# `tcpi_snd_wnd`, 32 bits each in the Mac's own byte order. getsockopt() is asked for these bytes alone.
CONNECTION_INFO_START = struct.Struct("=4B7I")
# Where among those fields `tcpi_snd_wnd` is, the window the peer offers in bytes with its scale applied: `10`, the
# last.
SEND_WINDOW_FIELD = 10

# The mouse's units one request moves the pointer by at most: `2`, small
# enough that NeXTSTEP does not speed the pointer up.
MOUSE_STEP = 2
# The pause between two of those requests, in seconds: `0.03`.
MOUSE_PAUSE_SECONDS = 0.03
# The mouse's units that take the pointer into a corner from anywhere: `2400`, more than the width of the cube's display
# and a NeXTdimension's together.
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
# How far, in pixels across and down, click_at() takes the pointer at most to measure how far it moves for the mouse's
# units before it aims at its target: `100`. A first move aimed with FIRST_POINTER_SCALE took next4's pointer past the
# compared part of the picture on its way to a close button 822 pixels across (2026-12-03), and a move this short stays
# inside it at twice that scale.
MEASURING_PIXELS = 100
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
# How long the drag check waits for NeXTSTEP to have drawn after a click or a drag, in seconds: `300`, five
# screenshots of a minute each, as a slow NeXT takes them (#205). It looks from the moment the mouse's button is up.
SETTLE_WAIT_SECONDS = 300
# How often the drag check drags the window on after the way back, by the pixels it is still off, until its title bar
# is where it was: `3`. The mouse's units do not map to whole pixels, so the way back is not the way there.
BRING_BACK_TRIES = 3

# The Control Board's panel the panel-place check moves: Startup, whose picture holds nothing that changes by itself, as
# Info's speed and Sound's Playing On do.
PANEL_PLACE_ENTRY = testloop.ENTRY_STARTUP
# The key of the settings file that keeps where Startup was left (PRVSLY_SETTING_PANEL_STARTUP_AT in
# core/settings/settings.h), and what parts its value, `column,row` (kPlaceSeparator in interface/f12/panel_place.cpp).
PANEL_PLACE_KEY = "panel_startup_at"
PANEL_PLACE_SEPARATOR = ","
# How far the panel-place check drags the panel, in pixels: `40` right and `60` down. Startup, 628 by 314 pixels from
# 126,8, stays inside the smallest picture of the menu, 800 by 600 (MenuArea() in interface/f12/menu_area.hpp), so the
# menu need not hold it back at an edge.
PANEL_DRAG_PIXELS = (40, 60)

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
# How long requests_taken() waits for the emulator to take a request of the admin's, such as the disk the NeXT boots,
# in seconds: `30`. Its next tick takes it (prvsly_next_request_drive() in emulator/previous/machine/next_machine.h).
REQUEST_WAIT_SECONDS = 30

# The poweroff check's route, a session route with no body that shuts NeXTSTEP down and then switches the Pi off
# (kPathPiPowerOff in interface/admin-emulator/emulator_routes.cpp).
POWER_OFF_ROUTE = "/api/pi/poweroff"
# What that route answers once NeXTSTEP has gone and the Pi is about to switch off (EmulatorRoutes::AnswerJob()
# there): the reason `board.on-its-way` (kReasonOnItsWay) and the action `poweroff` (kActionPowerOff in
# interface/admin-emulator/emulator_routes.hpp) in the member `action` (kKeyAction), beside `ok` true and `running`
# false.
POWER_OFF_REASON = "board.on-its-way"
POWER_OFF_ACTION = "poweroff"
ACTION_MEMBER = "action"
# The member of the admin's status that names the Pi's boot, a new one at every start (testloop.wait_for_new_boot()).
BOOT_MEMBER = "boot"
# The headers the poweroff check reads its answer's wait from, relative to the repository's root
# (power_off_answer_seconds()). The admin answers the poweroff request only once NeXTSTEP has shut down, and sends
# nothing before (Kiosk::Stop() in interface/admin-emulator/kiosk.cpp). Before the power key it waits for a NeXT younger
# than kBootedAfterSeconds in KIOSK_HEADER until its Workspace shows or its screen stands still, so a NeXT still starting
# can take up to kBootedAfterSeconds. After the key NeXTSTEP has kWaitSeconds in NEXT_SHUTDOWN_HEADER to switch itself
# off, which the kiosk takes as its kShutdownSeconds.
KIOSK_HEADER = os.path.join("interface", "admin-emulator", "kiosk.hpp")
BOOTED_AFTER_NAME = "kBootedAfterSeconds"
NEXT_SHUTDOWN_HEADER = os.path.join("core", "next", "next_shutdown.hpp")
SHUTDOWN_WAIT_NAME = "kWaitSeconds"
# What the poweroff request's wait adds to those two, in seconds: `30`, for the screenshots the kiosk takes between its
# looks at the screen, the Power panel it answers every few seconds, and the answer's way to the check.
POWER_OFF_ANSWER_MARGIN_SECONDS = 30
# How long the Pi may still answer after the poweroff answer, in seconds: `30`. The admin acts once the client has
# closed its end (Server::Linger() in interface/admin-frame/server.cpp), and the kernel writes its log out before it
# switches the Pi off (Kernel::PowerOff() in boards/raspberry-pi/kernel/pi_kernel.cpp).
POWER_OFF_SILENCE_WAIT_SECONDS = 30
# How long the Pi has to stay silent once it stopped answering, in seconds: `60`, three times the `21` s the restart
# step of a start took on next4, next5 and next500 on 2026-11-26, so a Pi that restarted rather than switched off
# answers within it.
POWER_OFF_SILENT_SECONDS = 60
# How long the poweroff check waits for the Pi's power to be restored by hand, in seconds: `7200`, two hours, since
# that is done whenever somebody comes by the Pi: the Pi 4 B's plug pulled and plugged again (docs/PI4.md), the Pi 5's
# or Pi 500's power button or key pressed (docs/PI5.md).
POWER_RESTORE_WAIT_SECONDS = 7200
# What the poweroff check asks of whoever comes by the Pi, with the Pi's name.
POWER_RESTORE_REQUEST_FORMAT = ("%s is switched off: restore its power by hand, a Pi 4 B's plug pulled and plugged "
                                "again, a Pi 5's or Pi 500's power button or key pressed")

# The restart-sign-in check's route for the admin page's Raspberry Pi window, a session route with no body that
# restarts the Pi at once, without asking the NeXT (kPathPiReboot in interface/admin-emulator/emulator_routes.cpp).
PI_REBOOT_ROUTE = "/api/pi/reboot"
# The member of the admin's status that says what the Pi is about to do, and its value while a restart is under way
# (kKeyPower and kPowerRestart there).
POWER_MEMBER = "power"
POWER_RESTART = "restart"
# The line the Pi logs as a restart keeps the admin's sessions, and the line the next start logs as it takes them back,
# each with the count (Power() in emulator/previous/machine/requests.cpp, TakeKeptSessions() in
# boards/raspberry-pi/admin/kept_sessions_file.cpp).
SESSIONS_KEPT_PATTERN = re.compile(r"the admin keeps (\d+) sessions for the next start")
SESSIONS_TAKEN_PATTERN = re.compile(r"Took back (\d+) sessions the restart kept")

# The start-guard check's route, a test build's session route with no body that answers the admin's count of starts in
# STARTS_MEMBER and restarts the Pi as testloop.REBOOT_ROUTE does, NeXTSTEP shut down first, with the count kept
# through the restart (kPathRestartKeepingStarts and kKeyStarts in interface/admin-test/test_routes.cpp).
KEEPING_STARTS_ROUTE = "/api/test/restart-keeping-starts"
STARTS_MEMBER = "starts"
# The header that defines the start guard's numbers, relative to the repository's root, and their names
# (start_guard_numbers()): the count at which the kernel leaves the admin off, and the seconds after which a boot with
# the admin off clears it.
START_GUARD_HEADER = os.path.join("interface", "admin-frame", "start_guard.hpp")
STARTS_LIMIT_NAME = "kStartsLimit"
PROOF_SECONDS_NAME = "kProofSeconds"
# The lines a boot with the admin left off logs, in order: the kernel's as it leaves the admin off, with the count it
# read (StartAdminServer() in boards/raspberry-pi/admin/admin_start.cpp), and AdminOffTask's once it cleared the count
# after kProofSeconds, with those seconds, and as a test build restarts the Pi (AdminOffTask::Run() in
# boards/raspberry-pi/admin/admin_task.cpp).
ADMIN_LEFT_OFF_FORMAT = "Left off after %d starts that did not last"
OFF_BOOT_CLEARED_FORMAT = "The Pi ran %d s with the admin off"
OFF_BOOT_RESTART_LINE = "A test build restarts the Pi, so its admin answers again"
# The kernel's line just before it switches the Pi off (Kernel::PowerOff() in boards/raspberry-pi/kernel/pi_kernel.cpp).
POWERING_OFF_MESSAGE = "Powering off"
# The kiosk-stop check's routes, session routes with no body (kPathRestart, kPathStop and kPathStart in
# interface/admin-emulator/emulator_routes.cpp): the restart shuts NeXTSTEP down and lets the NeXT come back, the stop
# shuts it down and holds the NeXT off, and the start lets it come back. Each answers `ok` true once it is done
# (EmulatorRoutes::Report() there), and the first two wait as the poweroff route does (power_off_answer_seconds()).
KIOSK_RESTART_ROUTE = "/api/kiosk/restart"
KIOSK_STOP_ROUTE = "/api/kiosk/stop"
KIOSK_START_ROUTE = "/api/kiosk/start"
# The member of the admin's status that holds the NeXT's age in whole seconds since it was switched on, null while it
# does not run (kKeyUptime in interface/admin-emulator/emulator_routes.cpp). The kiosk's wait for a young NeXT reads
# the same age (Kiosk::WaitForAStillScreen() in interface/admin-emulator/kiosk.cpp).
NEXT_AGE_MEMBER = "uptime_seconds"
# The largest difference between two screenshots that counts as a blinking text cursor, in pixels: `2` wide and `20`
# high. The Finder's search field that NeXTSTEP shows after a start on next4, next5 and next500 blinks a cursor of 1 by
# 15 pixels (2026-11-26).
CURSOR_WIDTH_MAX = 2
CURSOR_HEIGHT_MAX = 20
# How long blinking_cursor() looks for a blinking text cursor, in seconds: `5`, a screenshot every `0.5` s after the
# first. The Finder's cursor changed within two of them on all three Pis.
CURSOR_LOOK_SECONDS = 5
CURSOR_LOOK_EVERY_SECONDS = 0.5
# How long the menu and tone checks wait for the Control Board to show and to close, in seconds: `120`.
MENU_WAIT_SECONDS = 120
# The most Escapes that close the Control Board wherever F12 opened it: one for each panel that may be open, Info to
# Cooling..., each closing the key window, and one out of the menu (MenuInput::PanelKey() and MenuInput::MenuKey() in
# interface/f12/menu_input.cpp). F12 opens the menu with the panels left open or alone, never with a question or a
# chooser in front (MenuInput::Open() there).
ESCAPES_TO_CLOSE_MAX = testloop.ENTRY_COOLING + 2
# How long escape_until_closed() waits after each Escape for the state to say the menu closed, in seconds: `3`, and how
# often it reads the state meanwhile: `0.25`. The menu takes a key within its next round, a frame or two.
ESCAPE_WAIT_SECONDS = 3
ESCAPE_POLL_SECONDS = 0.25
# A key pressed with Shift held, by its USB HID usage, among the keys press_keys() presses.
Shifted = collections.namedtuple("Shifted", "usage")
# Shift-Tab, which takes the Control Board's focus to the control before, and from a panel's first control to its last, as
# Tab wraps at either end (MenuInput::ControlKey() in interface/f12/menu_input.cpp).
SHIFT_TAB = Shifted(testloop.USAGE_TAB)

# A value the menu-keys check changes in one of the Control Board's panels with the keyboard alone, and turns back: the
# panel's title, its entry (testloop.ENTRY_DISKS and the like), the keys from the panel's first control, where it opens
# with the focus, to the control or through its press, the route of the file the menu saves it to as it closes
# (SETTINGS_ROUTE or EMULATOR_CONFIG_ROUTE), the file's section that holds it, None for the settings file, which has
# none, its key there, whether an arrow steps it (MenuValue.arrows): True for a slider or a pop-up list, which the
# check steps by STEP_KEYS, and False where KEYS turn a switch themselves, the (section, key) of previous.cfg that has to
# read CONFIG_TRUE for the file to keep the value, or None, the default, for a value the file always keeps, and the keys
# pressed after the arrow (MenuValue.after_arrow): those that choose the row a pop-up list's arrow lit, and none, the
# default, for a slider, whose arrow chooses its step itself.
MenuValue = collections.namedtuple("MenuValue", "panel entry keys route section key arrows kept_with after_arrow",
                                   defaults=(None, ()))
# How previous.cfg writes a switch that is on.
CONFIG_TRUE = "TRUE"
# The floppy drive's connection in previous.cfg. A drive that is not connected keeps no write protection, as the menu
# writes it with Previous's own dialogs' rule (WriteDrive() in emulator/previous/machine/next_settings.cpp), so the
# menu-keys check sees its switch turn in the picture there (check_switch_shows()).
FLOPPY_CONNECTED = ("Floppy", "bDriveConnected0")
# The Downs that take the Disks panel's list to its last row, Floppy Drive, from whichever row it opens on: `9`, one
# fewer than its rows (kDrives in interface/f12/menu_structure.cpp), as a Down on the last row changes nothing.
DOWNS_TO_FLOPPY_DRIVE = 9
# The Tabs from the Disks panel's list to Write Protected with Floppy Drive chosen: past Drive Connected, `2`. The
# drive's Disk is a reading, and its kind's radio buttons show for a SCSI drive alone (kDriveControls there).
TABS_TO_WRITE_PROTECTED = 2
# The Tabs from the Keyboard & Mouse panel's first control, the keyboard's Layout, to Swap Command and Alternate: `1`
# (kKeyboard in interface/f12/menu_structure.cpp).
TABS_TO_SWAP = 1
# previous.cfg's Variable Speed. Off, it enables the Machine panel's CPU Clock slider (Enabled::FixedSpeed in
# interface/f12/menu_structure.hpp).
VARIABLE_SPEED = ("System", "bRealtime")
# Variable Speed's line in previous.cfg, as Previous writes it: `bRealtime = TRUE`. Group 1 is what comes before the
# value, group 2 the value. The cpu-clock check writes CONFIG_FALSE there (with_fixed_speed()).
VARIABLE_SPEED_LINE = re.compile(rb"^(%s\s*=\s*)(\w+)[ \t]*$" % VARIABLE_SPEED[1].encode("ascii"), re.MULTILINE)
# How previous.cfg writes a switch that is off.
CONFIG_FALSE = "FALSE"
# previous.cfg's clock of the NeXT's CPU in MHz, which the Machine panel's CPU Clock slider writes, the machine's own
# clock at Original (MegahertzAt() in core/next/next_choices.hpp, ComposeNextSettings() in
# emulator/previous/machine/next_settings.cpp): `nCpuFreq` in `[System]`.
CPU_CLOCK = ("System", "nCpuFreq")
# The arrows that take the CPU Clock slider from either end to the other: `4`, one fewer than the steps of kCpuClocks
# in core/next/next_choices.hpp. An arrow past an end, or past the highest step the Pi offers (CpuClocksFor() there),
# changes nothing, so these reach the end on every Pi.
CPU_CLOCK_ARROWS = 4
# The Shift-Tabs from the Network panel's first control, its connection, back to the time zone's pop-up list: `2`, past
# Apply to NeXTSTEP, the panel's last control, as the Time Zone group stands last (kNetworkGroups there). Counting back
# leaves out the Wi-Fi group's controls before it.
SHIFT_TABS_TO_TIME_ZONE = 2
# The Tabs from the Administration panel's first control, Activate Web UI, to Show Address at Start: `1`
# (kRemoteControl there).
TABS_TO_SHOW_ADDRESS = 1
# The values the menu-keys check changes, one a panel that holds a value, in the menu's order. Each is one whose change
# the menu puts into effect at once or after a restart without restarting anything itself (Effect in
# interface/f12/menu_structure.cpp), the floppy's Write Protected included (Effect::RestartsNextForHardDisk). The Startup
# panel's is its last control, Duration, which only a shown boot screen enables (Enabled::BootScreenOn); its switch
# Custom Boot-Screen is not turned, as the menu writes PRVSLY_SWITCH_ON for a setting that reads `animated` or `still`
# (core/settings/settings.h), which the way back would not give back.
MENU_VALUES = (
    MenuValue("Disks", testloop.ENTRY_DISKS,
              (testloop.USAGE_DOWN,) * DOWNS_TO_FLOPPY_DRIVE + (testloop.USAGE_TAB,) * TABS_TO_WRITE_PROTECTED
              + (testloop.USAGE_SPACE,), EMULATOR_CONFIG_ROUTE, "Floppy", "bWriteProtected0", False, FLOPPY_CONNECTED),
    MenuValue("Startup", testloop.ENTRY_STARTUP, (SHIFT_TAB,), SETTINGS_ROUTE, None, "boot_screen_seconds", True),
    MenuValue("Display", testloop.ENTRY_DISPLAY, (), SETTINGS_ROUTE, None, "scale", True),
    MenuValue("Sound", testloop.ENTRY_SOUND, (), SETTINGS_ROUTE, None, "volume", True),
    MenuValue("Keyboard & Mouse", testloop.ENTRY_KEYBOARD_MOUSE,
              (testloop.USAGE_TAB,) * TABS_TO_SWAP + (testloop.USAGE_SPACE,),
              EMULATOR_CONFIG_ROUTE, "Keyboard", "bSwapCmdAlt", False),
    MenuValue("Network", testloop.ENTRY_NETWORK, (SHIFT_TAB,) * SHIFT_TABS_TO_TIME_ZONE + (testloop.USAGE_SPACE,),
              SETTINGS_ROUTE, None, "timezone", True, after_arrow=(testloop.USAGE_RETURN,)),
    MenuValue("Administration", testloop.ENTRY_ADMINISTRATION,
              (testloop.USAGE_TAB,) * TABS_TO_SHOW_ADDRESS + (testloop.USAGE_SPACE,), SETTINGS_ROUTE, None,
              ADDRESS_SETTING, False),
)
# The arrows that step a slider or a pop-up list's lit row, in the order the check tries them: Up, a step to the value
# before, and Down, a step to the next (MenuInput::ControlKey() and MenuInput::PopUpKey() in
# interface/f12/menu_input.cpp). A slider's step past either end changes nothing, so where Up does not change the
# value, Down does; a pop-up list's comes round at its ends. The way back is the other arrow. A time zone that is an
# older fixed offset chooses no row, so its list opens on the first and the way back ends on a city, which the check
# reports as a value other than before.
STEP_KEYS = (testloop.USAGE_UP, testloop.USAGE_DOWN)
BACK_KEYS = {testloop.USAGE_UP: testloop.USAGE_DOWN, testloop.USAGE_DOWN: testloop.USAGE_UP}
# How long the menu-keys check and the Cooling panel's check wait for the file to hold a changed value after the menu
# closed (settled_file()), in seconds: `5`. The menu saves its files after the state says it closed (RunMenu() and
# Finish() in interface/f12/front/menu_front.cpp), which on next4 was done within the first two readings (2026-11-26).
# A step that changed nothing waits it out once.
SAVE_WAIT_SECONDS = 5
# How often that wait reads the file, in seconds: `0.5`.
SAVE_POLL_SECONDS = 0.5
# How long that wait lets the menu save before its first reading, in seconds: `1`. A reading holds the file open, and
# the card does not rename an open file (card::WriteReplaced()), so a reading in the instant of the save makes it fail
# with "previously.cfg was not saved". On next4 the save came 10 ms after the state said the menu closed (2026-11-28).
SAVE_SETTLE_SECONDS = 1
# What opens a section's line in previous.cfg, such as `[Floppy]`, and closes it.
SECTION_OPEN = "["
SECTION_CLOSE = "]"
# The entries the menu-keys check answers with Escape, which answers their question Cancel (MenuInput::QuestionKey() in
# interface/f12/menu_input.cpp), so nothing restarts and nothing powers off.
QUESTION_ENTRIES = (testloop.ENTRY_RESTART_NEXT, testloop.ENTRY_RESTART_PREVIOUSLY, testloop.ENTRY_POWER_OFF)
# How long the menu-keys check waits for the menu's picture to change or to come back, in seconds: `60`, as a
# screenshot of a slow NeXT takes up to a minute (#205).
PICTURE_WAIT_SECONDS = 60
# How far the pointer may lie off what the menu-keys check clicks in a panel, its close button or a part of it another
# panel leaves uncovered, in pixels, across and down: `4`, inside the button's 15 pixels (--window-button in
# previously-admin/design/kit/base.css) from its middle.
CLICK_SLACK = (4, 4)

# The measured mockup the Control Board is drawn after, whose Info panel's rows of lamps and load chart the info-lamps check
# reads the lamps' boxes from (docs/f12-mockup/README.md).
F12_LAYOUT = os.path.join(testloop.ROOT, "docs", "f12-mockup", "layout.json")
# The kind of a row of lamps and of a chart of them among a panel's parts in F12_LAYOUT.
LEDS_KIND = "leds"
CHART_KIND = "chart"  # As LEDS_KIND.
# The keys of the Info panel's rows of lamps in F12_LAYOUT, Core 0's first, in the order of the activity stream's cores.
CORE_ROW_KEYS = ("Core0", "Core1", "Core2", "Core3")
# The key of the Info panel's load chart in F12_LAYOUT.
LOAD_CHART_KEY = "LoadAverage"
# The kit's script that says how many lamps a chart's column has, by the name it declares it under
# (scripts/build/kit_meters.py), so the check splits the chart's lamps into columns as the kernel does.
KIT_SCRIPT = "previously-admin/interface/nextstep.js"
CHART_LAMPS_NAME = "CHART_LAMPS"
# The least any channel of a lit lamp's middle pixel holds: `0x60`. A dark lamp is `--lamp-dark`, `#262626`, and
# every color a lit lamp takes has a channel of `0x78` or more (previously-admin/design/kit/leds.css).
LIT_CHANNEL_MIN = 0x60
# How many lamps a core's row may light off the share the activity stream measured over the seconds before: `4`, a
# fifth of the row, as the row shows one half-second interval and the stream gives a mean over several.
CORE_LAMPS_SLACK = 4
# Seconds between the info-lamps check's two pictures of the Info panel: `6`, past the 5 s a load sample takes
# (admin::kLoadSampleSeconds in interface/admin-board/load_average.hpp), so the panel has redrawn its uptime and its
# chart's columns between them.
INFO_PICTURES_APART_SECONDS = 6

# One of the Sound panel's buttons the tone check presses: its label, as the panel shows it (kSoundButtons in
# interface/f12/menu_structure.cpp), the Tabs from the panel's first control to it, and whether it plays the tone the
# NeXT's way, through the NeXT's own sound at its 44.1 kHz, rather than straight to the output at the output's rate
# (prvsly_next_sound_test_tone() in emulator/previous/sound/sound_calls.cpp).
Tone = collections.namedtuple("Tone", "label tabs next_way")
# The tones in the order the tone check plays them, the order in which Tab walks to their buttons.
TONES = (Tone("Play NeXT Tone", testloop.TABS_TO_NEXT_TONE, True),
         Tone("Play Test Tone", testloop.TABS_TO_TEST_TONE, False))
# How far the tone check moves the pointer to the right at once while a tone plays, and back after it, in the mouse's
# units: `120`, as the check by hand on next4 and next5 on 2026-11-18 moved it (#163). Before the first tone the check
# takes the pointer into the top left corner of the menu's picture with one move by HOME_DISTANCE left and up, as the
# menu keeps its pointer inside its picture (Pointer::MoveTo() in interface/f12/menu_pointer.cpp), so the picture's
# right edge never stops the move to the right.
TONE_MOVE_UNITS = 120
# The header that defines the tone's length in seconds, relative to the repository's root, and the constant's name
# there (emulator/previous/sound/test_tone.hpp). tone_seconds() reads it, so the tone check gives a tone as long as a
# kernel built from this tree plays it.
TONE_HEADER = os.path.join("emulator", "previous", "sound", "test_tone.hpp")
TONE_SECONDS_NAME = "kToneSeconds"
# How a header defines a number the checks read (header_number()), with the constant's name in place of `%s`:
# `constexpr`, its type, the name and the number, such as `inline constexpr unsigned kToneSeconds = 3;` or `static
# constexpr double kWaitSeconds = 120.0;`. Group 1 is the number.
HEADER_NUMBER_FORMAT = r"\bconstexpr\s+[\w:]+\s+%s\s*=\s*(\d+(?:\.\d+)?)\s*;"
# The line the sound logs as a tone begins, after the kernel's source name, with the rate the tone is made at, and with
# ` (the NeXT's way)` for Play NeXT Tone (prvsly_next_sound_test_tone() in emulator/previous/sound/sound_calls.cpp):
# `prvsly: sound: test tone, 440 Hz at 48000 Hz`. Group 1 is the rate, and group 2 the NeXT's way, None without it.
TONE_LINE = re.compile(r"sound: test tone, 440 Hz at (\d+) Hz( \(the NeXT's way\))?$")
# The line the Pi's sound logs as it starts an output, after its source name `sound` (kLogSource and Pi4Sound::Start()
# in boards/raspberry-pi/sound/sound_output.cpp): the output's name and its rate, such as `sound: HDMI1 sound, 48000
# Hz`. The name is a USB sound device's product name, `USB` for a device without one, `HDMI0` or `HDMI1`, or `Headphone
# jack` (core/sound/sound_state.cpp). Group 1 is the name.
OUTPUT_LINE = re.compile(r"\bsound: (.+) sound, \d+ Hz$")
# What the tone check's line names as the output where the log since the Pi's start names none (output_in_use()).
NO_OUTPUT = "an output the log does not name"

# The characters of the passwords the admin-password check types into the Administration panel's entries: the lower
# case letters and the digits, each one key without Shift (testloop.typing_usages()), as the test API presses a key
# alone. Their counts lie from `12` to `20` characters, inside the 8 to 128 the admin takes (kPasswordShortest and
# kPasswordLongest in interface/admin-access/password.hpp), and each is drawn with Python's secrets module.
TEMPORARY_PASSWORD_CHARACTERS = testloop.LETTERS + testloop.DIGITS_ROW
TEMPORARY_PASSWORD_SHORTEST = 12
TEMPORARY_PASSWORD_LONGEST = 20
# The passwords the admin-password check draws (temporary_passwords()): two that differ, for the mismatch, and the one
# it sets, `3`.
TEMPORARY_PASSWORDS = 3
# The screens.json entries of the note under New Password once Set Password... has been answered yes: "Passwords do
# not match." where the two entries differ, and "Password changed." once the admin has set the new password
# (kAdminPasswordMismatch and kAdminPasswordChanged in interface/f12/admin_password.hpp).
MISMATCH_NOTE = "admin_password_mismatch"
CHANGED_NOTE = "admin_password_changed"
# How long the admin-password check waits for a note, in seconds: `60`. The admin task takes the request in its own
# loop (interface/admin-access/password_request.hpp) and hashes the password with scrypt
# (interface/admin-access/password.hpp), and a screenshot of a slow NeXT takes up to a minute (#205).
NOTE_WAIT_SECONDS = 60
# The file in the admin-password check's folder that keeps the screen where a note did not show.
NOTE_PICTURE_FILE = "note.ppm"
# The name of the admin-password check, as the folder that keeps its picture names it (FOLDER_PREFIX_FORMAT):
# `admin-password`.
ADMIN_PASSWORD_STEP = "admin-password"

# How long the network check waits for the log since the Pi's start to hold the line of the name's answer and the line
# of the clock, in seconds: `120`. The network brings both up some seconds after the start, before the Workspace.
NETWORK_LINES_WAIT_SECONDS = 120
# The line the network logs once the Pi answers to its name (responder.cpp), the name `next4` and its `.local`
# following `Answers to `, and the part of the line it logs once the clock is set from NTP (clock.cpp).
NAME_LINE_PATTERN = re.compile(r"Answers to \S+\.local")
CLOCK_LINE_MARK = "Time set from NTP: "
# What a missing line means, as the network check's failure names it.
NAME_MISSING = "the Pi does not answer to its name"
CLOCK_MISSING = "its clock is not set from NTP"
# The line Circle's xHCI endpoint logs for a transfer that ended with an error (xhciendpoint.cpp), with the completion
# code and the endpoint: `Transfer error 4 on endpoint 1`.
USB_TRANSFER_ERROR_PATTERN = re.compile(r"Transfer error \d+ on endpoint \d+")
# The line a USB hub logs for a request it could not make on one of its ports, after which it goes on
# (usbstandardhub.cpp): `Cannot get port status (port 1)`, or `Cannot clear C_PORT_CONNECTION (port 2)` with
# C_PORT_ENABLE or C_PORT_RESET in its place.
HUB_PORT_FAILURE_PATTERN = re.compile(r"Cannot (?:get port status|clear C_PORT_[A-Z]+) \(port \d+\)")
# What the usb check says of a start without either line.
USB_CLEAN_TEXT = "no USB transfer error and no failed hub port request since the Pi started"
# What it says of a start with them: the count of each, then each line in quotes, joined by USB_LINES_SEPARATOR.
USB_ERRORS_FORMAT = "USB transfer errors since the Pi started: %d, failed hub port requests: %d, and the Pi runs on: %s"
USB_LINES_SEPARATOR = "; "
# What each line ends with that Circle's scheduler logs for a call from a core other than 0: `, tasks run on core 0
# only`. The line begins with the call, such as `Yield`, `usSleep` or `Wait for a set event`, followed by the core and
# the return address; the scheduler logs the first call from each return address.
SCHEDULER_LOG_MARK = ", tasks run on core 0 only"
# What a failure says where the Pi's log could not be read, with the reason (first_scheduler_call(), saved_evidence()).
LOG_UNREADABLE_FORMAT = "the Pi's log could not be read: %s"
# What a failure says where the Pi's structured state could not be read, with the reason (saved_evidence()).
STATE_UNREADABLE_FORMAT = "the Pi's system state could not be read: %s"
# The files in saved_evidence()'s folder, with the Pi's name and the UTC time of the incident (EVIDENCE_TIME_FORMAT):
# the Pi's log since its start, and its structured state (GET /api/test/system-state), as read before the Pi or the NeXT
# is started again.
LOG_FILE_FORMAT = "%s-log.txt"
STATE_FILE_FORMAT = "%s-system-state.json"
# How the UTC time of an incident reads in those names: `20261123T105532Z`.
EVIDENCE_TIME_FORMAT = "%Y%m%dT%H%M%SZ"
# How far the structured state is indented where it is saved: `2`.
STATE_FILE_INDENT = 2
# How the name of a folder that keeps a check's files begins, with the name of the check or step: `checks-drag-` for
# the pictures of the drag check, `checks-start-` for the log of a start that failed.
FOLDER_PREFIX_FORMAT = "checks-%s-"

# The option that names a kernel to put on the Pi before the checks: `--kernel FILE`.
KERNEL_OPTION = "--kernel"
# The option that names how often the Pi is started, each start followed by the checks: `--starts N`.
STARTS_OPTION = "--starts"
# The fewest starts STARTS_OPTION takes: `1`.
FIRST_START = 1
# The starts where STARTS_OPTION names none: `1` with KERNEL_OPTION, the start onto the kernel, and `0` without it,
# where the checks run on the NeXT as it is.
KERNEL_STARTS = 1
NO_STARTS = 0
# The checks that read NeXTSTEP's speed, the cores' load or its screen, which a NeXTSTEP still busy with its start
# would change, so a start waits for NeXTSTEP to be quiet (wait_for_quiet()) where one of them follows it. network,
# window, card-hold, log-hold and scheduler read the admin and the log rather than NeXTSTEP, tone and admin-password read the F12
# menu's picture, which shows in place of NeXTSTEP's while the machine's tick is paused for the menu (RunMenu() in
# interface/f12/front/menu_front.cpp), and restart shuts NeXTSTEP down, so none of them waits.
QUIET_CHECKS = ("cores", "menu", "drag", "load", "boink")
# How long NeXTSTEP has to have run at full speed to count as quiet, in seconds: `20`. After its Workspace showed,
# NeXTSTEP was quiet for up to 11 s, then busy for 10 to 15 s, and quiet at full speed from then on, on next4 and next5
# in eight starts (2026-11-17), so a window of 20 s takes in part of that busy stretch wherever it begins.
QUIET_SECONDS = 20
# How long a start waits for NeXTSTEP to be quiet, in seconds: `300`. The busy stretch ended within 26 s of the
# Workspace in those eight starts, and a slow NeXT takes its time (#205).
QUIET_WAIT_SECONDS = 300
# How often the wait for quiet reads the structured state, in seconds: `1`. Each step from one reading to the next is
# a second of NeXTSTEP's speed, and the wait ends within a second of the quiet.
QUIET_POLL_SECONDS = 1
# How far a quiet second's speed may lie from full speed, in percentage points: `2`. The quiet seconds after the busy
# stretch ran at 99 to 101% on next4 and next5, and the busy ones at 64 to 96% and, catching up, at 112 to 137%
# (2026-11-17).
QUIET_TOLERANCE = 2
# Microseconds in a second: `1000000`, as the speed readings count the machine's time in microseconds.
MICROSECONDS_PER_SECOND = 1000000
# The steps of a start, in the order restart_pi() takes them, as a start's line names them: NeXTSTEP's shutdown from
# its Power panel, the kernel's upload where the start puts one on the Pi, the Pi's restart until its status names a
# new boot, NeXTSTEP's start until its Workspace shows, and the wait until NeXTSTEP is quiet (wait_for_quiet()) where a
# check that needs it follows (QUIET_CHECKS).
STEP_SHUTDOWN = "shutdown"
STEP_UPLOAD = "upload"
STEP_RESTART = "restart"
STEP_WORKSPACE = "Workspace"
STEP_QUIET = "quiet"
# The fewest seconds the kernel's upload may take before the start that put it on fails, after its line, with the Pi
# running the kernel: `16`. The limit of a kernel is the larger of this and the seconds its size needs at
# UPLOAD_BYTES_PER_SECOND_MIN (upload_seconds_max()), so a small kernel is given 16 s and a large one is given more.
UPLOAD_SECONDS_MIN = 16
# The slowest rate in bytes per second at which a kernel's upload counts as running rather than hanging: `250000`, which
# is 0.25 MB/s. A test kernel of 9,675,912 bytes took 15 to 16.8 s on next5, about 0.6 MB/s, so a normal upload runs
# more than twice as fast as this rate. A kernel of 9,908,520 bytes is given 40 s.
UPLOAD_BYTES_PER_SECOND_MIN = 250000
# The name of a start, as the folder that keeps the Pi's log after a start that failed names it (saved_evidence()):
# `start`.
START_STEP = "start"
# The name of the network check, as the folder that keeps the Pi's log after it failed names it (saved_evidence()):
# `network`.
NETWORK_STEP = "network"
# The name of the system-fetch check, as the folder that keeps the Pi's log of a failed start from the fetched disk
# names it (saved_evidence()): `system-fetch`.
SYSTEM_FETCH_STEP = "system-fetch"
# The name of the first-start check, as the folder that keeps the Pi's log of a failed first start and the screen it
# showed names it (saved_evidence(), FOLDER_PREFIX_FORMAT): `first-start`.
FIRST_START_STEP = "first-start"
# The name of the tone check, as the folder that keeps its pictures names it (FOLDER_PREFIX_FORMAT): `tone`.
TONE_STEP = "tone"

# config.txt's boost line, `arm_boost=1` or `arm_boost=0` in its `[pi4]` section, which the Machine panel's switch ARM
# at 1800 MHz turns in place as the Control Board closes (kArmBoostLineOn and kArmBoostLineOff in
# interface/admin-kernel/arm_boost.hpp, WriteArmBoost() in interface/f12/front/menu_front.cpp). Group 1 is its value,
# SETTING_ON or SETTING_OFF.
BOOST_LINE = re.compile(r"^arm_boost=([01])$", re.MULTILINE)
# The boost line with VALUE, SETTING_ON or SETTING_OFF.
BOOST_LINE_FORMAT = "arm_boost=%s"
# The line the kernel logs as it starts, after its source name, with the ARM's clock and the range Circle's CCPUThrottle
# gives it, in MHz (Kernel::Start() in boards/raspberry-pi/kernel/pi_kernel.cpp): `CPU clock 1800 MHz (600 to 1800
# MHz)`. Groups 1 to 3 are the clock, the lowest and the highest.
CPU_CLOCK_LINE = re.compile(r"CPU clock (\d+) MHz \((\d+) to (\d+) MHz\)")
# The ARM's clock in MHz as the kernel logs it at a start: now, lowest and highest.
Clock = collections.namedtuple("Clock", "now lowest highest")
# The fan's settings as the Cooling panel shows them (shown_fan()): the mode, FAN_HOLD or FAN_ON_OFF, the target and
# the switch-on temperature, each in whole degrees Celsius at one of its slider's steps.
Fan = collections.namedtuple("Fan", "mode target on_temp")
# What the settings reader takes as a whole number (WholeNumber() in core/numbers/whole_number.hpp): decimal digits,
# with a minus sign before them for one below zero.
WHOLE_NUMBER = re.compile(r"-?[0-9]+")
# What starts a comment line in the settings file, which the reader leaves out (kComment in
# core/settings/settings_table.cpp), and what it leaves out around a line, its key and its value (kLineSpace there).
SETTINGS_COMMENT = b"#"
SETTINGS_LINE_SPACE = b" \t\r"

# The software routes (kPathSoftware and the paths beside it in interface/admin-software/software_routes.cpp): the
# catalog, a lookup, a download and taking an entry out, and the File Viewer's tree (`/api/files`), whose Discs folder
# shows a downloaded image.
SOFTWARE_ROUTE = "/api/software"
SOFTWARE_LOOKUP_ROUTE = "/api/software/lookup"
SOFTWARE_DOWNLOAD_ROUTE = "/api/software/download"
SOFTWARE_REMOVE_ROUTE = "/api/software/remove"
FILES_ROUTE = "/api/files"
# The test build's route that deletes a file of the Discs folder, the image's file name in its query under
# REMOVE_DISC_NAME_KEY (interface/admin-test/test_routes.hpp), and the reason it refuses one the folder does not hold.
REMOVE_DISC_ROUTE = "/api/test/remove-disc"
REMOVE_DISC_NAME_KEY = "name"
REASON_NO_DISC = "test.no-disc"
# The archive.org address the software-download check looks up: the file of the one shipped entry, the NeXTSTEP 3.3
# Developer CD (ShippedSoftware() in interface/admin-software/software_catalog.cpp), so the answer can be held against
# the catalog's own size and digest.
LOOKUP_ADDRESS = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso"
# The seconds a lookup's answer may take, and a read of it may wait: `90`. The admin answers once archive.org has
# answered the metadata and the cover, and each may stay silent for kLookupSilenceSeconds, `20`
# (interface/admin-software/software_lookup.hpp), so testloop's HTTP_TIMEOUT_SECONDS would end the wait too early.
LOOKUP_ANSWER_SECONDS = 90
# The members of the software routes' requests and answers (answers.d.ts): `entry`, `address`, `entries`, `removed`,
# `download`, `fields`, `reason`, `ok`, `identifier`, `kind`, `size`, `digest`, `algorithm`, `downloaded`,
# `origin`, `done`, `of`, `running` and `outcome`.
ENTRY_MEMBER = "entry"
ADDRESS_MEMBER = "address"
ENTRIES_MEMBER = "entries"
REMOVED_MEMBER = "removed"
DOWNLOAD_MEMBER = "download"
FIELDS_MEMBER = "fields"
REASON_MEMBER = "reason"
OK_MEMBER = "ok"
IDENTIFIER_MEMBER = "identifier"
KIND_MEMBER = "kind"
SIZE_MEMBER = "size"
DIGEST_MEMBER = "digest"
ALGORITHM_MEMBER = "algorithm"
DOWNLOADED_MEMBER = "downloaded"
ORIGIN_MEMBER = "origin"
DONE_MEMBER = "done"
OF_MEMBER = "of"
RUNNING_MEMBER = "running"
OUTCOME_MEMBER = "outcome"
# The members the catalog's listing and an entry to save have beside those (WriteListing() in software_routes.cpp and
# SoftwareEntry in software_catalog.hpp): the system the machine boots, the groups, an entry's group, systems, version,
# description and cover, and the identifier a save writes over, `null` to add an entry.
BOOTED_MEMBER = "booted"
GROUPS_MEMBER = "groups"
GROUP_MEMBER = "group"
SYSTEMS_MEMBER = "systems"
VERSION_MEMBER = "version"
DESCRIPTION_MEMBER = "description"
COVER_MEMBER = "cover"
REPLACING_MEMBER = "replacing"
# The members of an entry of the File Viewer's tree (files_tree.cpp): `path` and `bytes`.
PATH_MEMBER = "path"
BYTES_MEMBER = "bytes"
# The kind of an entry whose file is a CD image, in the catalog and in the tree: `disc` (kKindDisc).
DISC_KIND = "disc"
# The digest a lookup answers, which archive.org states for every file: `sha1`, with SHA1_DIGITS lowercase hexadecimal
# digits, `40` (kDigestAlgorithms in software_catalog.hpp).
SHA1_ALGORITHM = "sha1"
SHA1_DIGITS = 40
SHA1_DIGIT = re.compile(r"^[0-9a-f]{%d}$" % SHA1_DIGITS)
# The reasons the software routes give (interface/admin-software/software_reasons.hpp): a lookup that found one file,
# a download that started, and one that ended whole, its size and digest the entry's.
LOOKUP_FOUND = "lookup.found"
DOWNLOAD_STARTED = "download.started"
DOWNLOAD_FINISHED = "download.finished"
# The origin of an entry added on the machine (kOriginNames in software_routes.cpp): `added`.
ADDED_ORIGIN = "added"
# Where a downloaded image stands in the tree, before its name, and its suffix after the entry's identifier
# (kTreeDiscsPath and kTreePathStep in interface/admin-frame/folder_part.hpp, kDiscImageSuffix in interface/admin-software/software_download.hpp).
DISCS_TREE_PREFIX = "/Discs/"
DISC_IMAGE_SUFFIX = ".iso"
# The least speed a download is given time for, in bytes a second: `131072`, 128 KiB/s. archive.org sets the speed,
# and next5 receives about 180 KB/s from it, so the deadline catches a download that crawls and never one that runs at
# archive.org's pace. A download that stalls the admin gives up itself (kDownloadSilenceSeconds). The admin cannot
# cancel a download, so one that outlives this deadline still writes its image after the check has restored the card.
DOWNLOAD_BYTES_PER_SECOND_LEAST = 131072
# The seconds a download is given beyond its size at that speed: `120`, twice the silence after which the admin gives a
# download up itself (kDownloadSilenceSeconds, `60`), so its own outcome comes before this deadline does.
DOWNLOAD_WAIT_SLACK_SECONDS = 120
# How often a running download's progress is noted (note()), in seconds: `60`.
DOWNLOAD_NOTE_EVERY_SECONDS = 60
# The bytes of a MB, as the check's line counts an image's size: `1000000`.
BYTES_PER_MB = 1000000

# The setup routes (interface/admin-disks/disk_routes.hpp): GET answers the systems, the room and the job under way,
# POST starts a fetch; and the route that has the NeXT boot a system's disk.
SETUP_ROUTE = "/api/setup"
BOOT_DISK_ROUTE = "/api/disk"
# The test build's route that deletes the disk a fetch of a system wrote, the system's identifier in its query under
# REMOVE_SYSTEM_NAME_KEY, and the reason it refuses one whose disk the card does not hold
# (interface/admin-test/test_routes.hpp).
REMOVE_SYSTEM_ROUTE = "/api/test/remove-system"
REMOVE_SYSTEM_NAME_KEY = "name"
REASON_NO_SYSTEM = "test.no-system"
# The reason the same route gives where the card refuses to remove the disk, as a file that is open is never removed
# (kReasonSystemNotRemoved in interface/admin-test/test_routes.cpp).
REASON_SYSTEM_NOT_REMOVED = "test.system-not-removed"
# The test build's route that reads the disk a fetch of a system wrote back from the card a part an ask, the system's
# identifier in its query under REMOVE_SYSTEM_NAME_KEY and where it goes on from under SYSTEM_DIGEST_FROM_KEY, and
# answers the bytes read under SYSTEM_DIGEST_READ_MEMBER and, once the whole disk is read, its SHA-1 under
# SYSTEM_DIGEST_MEMBER (interface/admin-test/test_routes.hpp).
SYSTEM_DIGEST_ROUTE = "/api/test/system-digest"
SYSTEM_DIGEST_FROM_KEY = "from"
SYSTEM_DIGEST_READ_MEMBER = "read"
SYSTEM_DIGEST_MEMBER = "sha1"
# The variable that names the folder of the systems' disks on this Mac, each `<identifier>.dd`, which a fetched disk
# is compared with; unset, none is compared.
SYSTEM_DISKS_VARIABLE = "PRVSLY_SYSTEM_DISKS"
# The bytes the Mac reads of a local disk at a time to hash it: `4194304`, 4 MiB.
LOCAL_DIGEST_READ_BYTES = 4 * 1024 * 1024
# The test build's route that names the system the next start fetches, as a card Raspberry Pi Imager wrote names it,
# with the system's identifier in its query under FIRST_SYSTEM_NAME_KEY, and removes that name without a query
# (interface/admin-test/test_routes.hpp).
FIRST_SYSTEM_ROUTE = "/api/test/first-system"
FIRST_SYSTEM_NAME_KEY = "name"
# The systems the first-start check has the Pi fetch on its first start, one after another: OPENSTEP 4.2 and
# NeXTSTEP 3.3, the default system (kDefaultSystem in interface/admin-disks/known_systems.hpp).
FIRST_START_SYSTEMS = ("openstep-4.2", "nextstep-3.3")
# The screens.json entry of the panel in which each of FIRST_START_SYSTEMS asks for a language and a keyboard, which
# its fetched disk starts to in place of the Workspace.
WELCOME_PANEL_SCREEN = "welcome_panel"
# The dialog Previous waits in while a first start fetches its system (DialogName() in core/next/next_dialog.cpp):
# `first_start`.
FIRST_START_DIALOG = "first_start"
# The seconds a restarted Pi is given to show the first start: `120`, the time a start takes to its network and more.
FIRST_START_SHOWN_SECONDS = 120
# The lines the Pi logs of a first start that put its disk on the card (PiAdmin::StepFirstStart() in
# boards/raspberry-pi/admin/pi_admin.cpp, with the system's identifier in place of %s and the phase kDone, `4`), and of
# the machine it then sets (RunFirstStart() in emulator/previous/machine/first_start.cpp).
FIRST_START_DONE_LINE = "First start of %s: phase 4"
FIRST_START_MACHINE_LINE = "the first start set the NeXT to start from "
# The file a screen of the first start is kept in, in the check's folder, with the system's identifier in place of %s.
FIRST_START_SCREEN_FORMAT = "first-start-%s.ppm"
# The file the NeXT's screen is kept in where it did not show its Workspace after the first start, in the check's
# folder, with the system's identifier in place of %s.
FIRST_START_NEXT_SCREEN_FORMAT = "first-start-%s-next.ppm"
# The start and the end of the line the Pi logs where it leaves a file it was asked to remove, because the file is open
# (card::Remove() in boards/raspberry-pi/storage/card.cpp), the file's path between them.
OPEN_FILE_KEPT_START = "Not removing "
OPEN_FILE_KEPT_END = ": it is open"
# The members of the setup's requests and answers (setup_fields.cpp, job_record.hpp, disk_routes.cpp): the job asked
# for and its system, a system's disk on the card, its unpacked size and whether it is booted, the room needed and left, the job's record, what the
# admin offers and the setup jobs it takes, a record's end and failure, a step's part, and the disk to boot.
DO_MEMBER = "do"
SYSTEM_MEMBER = "system"
HERE_MEMBER = "here"
UNPACKED_MEMBER = "unpacked"
BOOTING_MEMBER = "booting"
NEEDS_MEMBER = "needs"
ROOM_MEMBER = "room"
PROGRESS_MEMBER = "progress"
CAPABILITIES_MEMBER = "capabilities"
SETUP_CAPABILITY = "setup"
FINISHED_AT_MEMBER = "finished_at"
FAILED_MEMBER = "failed"
PART_MEMBER = "part"
DISK_MEMBER = "disk"
# The job POST SETUP_ROUTE takes, and the reasons the setup and the disk route give (kJobFetch in system_fetcher.hpp,
# disk_reasons.hpp): a job taken, a disk the NeXT boots from its next start, and one it boots already.
FETCH_JOB = "fetch"
SETUP_ASKED = "setup.asked"
DISK_BOOTING = "disk.booting"
DISK_WAS_ALREADY_SET = "disk.was-already-set"
# The least speed an unpacked disk is given time for as it is written to the card, in bytes a second: `262144`,
# 256 KiB/s. next5 unpacks nextstep-2.2 at about 484000 bytes a second (1956160142 bytes in 4045 s on
# 2026-12-08), and the deadline only has to end a fetch that hangs.
UNPACK_BYTES_PER_SECOND_LEAST = 262144

# The copy routes (disk_routes.hpp): a backup of a system's disk into the folder of copies, and a copy put back over
# that disk, with the copy's file name under BACKUP_MEMBER; and the jobs their records name (kJobBackUp and kJobRestore
# in interface/admin-disks/copy_job.hpp).
BACKUP_ROUTE = "/api/disk/backup"
RESTORE_ROUTE = "/api/disk/restore"
BACKUP_MEMBER = "backup"
BACKUP_JOB = "back-up"
RESTORE_JOB = "restore"
# The reason a copy fails with where a drive holds its system's disk, at its start or as it takes its place
# (kReasonMachineIsRunning in disk_reasons.hpp), and the member of a failure that names its reason.
REASON_MACHINE_IS_RUNNING = "setup.machine-is-running"
FAILED_REASON_MEMBER = "reason"
# The line the emulator logs where it keeps a copy from its place, as a drive holds the file (kPlaceHeldLine in
# emulator/previous/machine/requests.cpp), the file's path after it.
PLACE_HELD_LINE = "a file is not put in place, because a drive holds "
# The test build's route that writes a test disk under a system's own name, the system's identifier in its query under
# MAKE_DISK_NAME_KEY (interface/admin-test/test_routes.hpp). Its disk is kTestDiskBytes of zeros
# (interface/admin-test/test_disk.hpp), 16 MiB, which a copy takes well over a hundred of the admin's turns to move.
MAKE_DISK_ROUTE = "/api/test/make-disk"
MAKE_DISK_NAME_KEY = "name"
# The seconds MAKE_DISK_ROUTE may take to answer, and to stay silent while it writes: `120`. The route writes the test
# disk in one go before it sends a byte, which a Pi 5's card took 27 s for, longer than testloop.HTTP_TIMEOUT_SECONDS.
MAKE_DISK_SECONDS = 120
# The test build's route that deletes a copy from the folder of copies, its file name in its query under
# REMOVE_BACKUP_NAME_KEY, and the reason it refuses a name the folder holds no file of.
REMOVE_BACKUP_ROUTE = "/api/test/remove-backup"
REMOVE_BACKUP_NAME_KEY = "name"
REASON_NO_BACKUP = "test.no-backup"
# Where the File Viewer's tree shows the systems' disks, and the copies inside them (kDisksTreePath and
# kBackupsTreePath in interface/admin-disks/files_tree.cpp).
DISKS_TREE_PATH = "/Disks"
BACKUPS_TREE_PATH = "/Disks/Backups"
# How long a copy of the test disk is waited for, in seconds: `120`. It only ends a copy that hangs, as the check's
# line names the seconds each copy took.
COPY_WAIT_SECONDS = 120
# The name of the held-restore check, as the folder that keeps the Pi's state of a failed step names it
# (saved_evidence()): `held-restore`.
HELD_RESTORE_STEP = "held-restore"

# The test build's route that has the emulator's core hold the card for a while, the milliseconds in its query under
# CARD_HOLD_MS_KEY (`POST /api/test/card-hold?ms`, interface/admin-test/test_routes.hpp), and the reason it refuses a
# hold while the emulator's core has not taken the one asked for before.
CARD_HOLD_ROUTE = "/api/test/card-hold"
CARD_HOLD_MS_KEY = "ms"
REASON_CARD_HOLD_PENDING = "test.card-hold-pending"
# The milliseconds each hold of the card-hold check lasts: `2000`, the most the route takes (kCardHoldMsMax in
# interface/admin-test/test_machine.hpp), which stays below the three seconds after which the Pi reports the emulator's
# core as stalled.
CARD_HOLD_MS = 2000
# The holds the card-hold check measures: `5`.
CARD_HOLD_ROUNDS = 5
# The least share of a hold that the read of config.txt right after it has to wait for the hold to count as taken:
# `0.9`. The read waits on the card's lock until the hold ends, so a read that comes back sooner ran before the
# emulator's core took the hold.
CARD_HOLD_SHARE_MIN = 0.9
# How often a hold is asked for before its round fails, where the read came back early or the route refused the hold as
# pending: `5`.
CARD_HOLD_TRIES = 5
# How long the check waits before it asks again for a hold the route refused as pending, in seconds: `0.5`. The
# emulator's core takes a hold the next time it looks at the card's requests.
CARD_HOLD_PENDING_SECONDS = 0.5
# The program that pings the Pi from the Mac during the card-hold check. Its replies show whether the Pi's network
# stalls while the emulator's core holds the card.
PING_PROGRAM = "/sbin/ping"
# The seconds between two pings: `0.01`. macOS's ping(8) lets only the super-user give -i a value below 0.002 s, and
# 10 ms resolves a gap well below REPLY_GAP_MS_MAX while a hold of CARD_HOLD_MS sends 200 pings.
PING_INTERVAL_SECONDS = 0.01
# ping's options: the interval between pings, addresses as numbers, and the time each reply arrived at the start of its
# line (an Apple addition).
PING_INTERVAL_OPTION = "-i"
PING_NUMERIC_OPTION = "-n"
PING_TIME_OPTION = "--apple-time"
# A reply as ping prints it with PING_TIME_OPTION: `15:24:25.913731 64 bytes from 127.0.0.1: icmp_seq=0 ttl=64
# time=0.067 ms`. Group 1 is the local time of day the reply arrived (PING_TIME_FORMAT), group 2 its sequence number,
# group 3 its round trip in milliseconds.
PING_REPLY_LINE = re.compile(r"^(\d{2}:\d{2}:\d{2}\.\d+) \d+ bytes from [^:]+: icmp_seq=(\d+) ttl=\d+ time=([\d.]+) ms")
# How ping writes that time of day, for datetime.datetime.strptime().
PING_TIME_FORMAT = "%H:%M:%S.%f"
# How far a reply's time of day may lie before the one printed before it and still count as the same day: half a day.
# A time further back is past midnight, so its reply arrived on the next day.
PING_MIDNIGHT_SLACK = datetime.timedelta(hours=12)
# How long the card-hold check waits for ping's first reply, and for a reply to a ping sent after the last hold, in
# seconds: `10`.
PING_REPLY_WAIT_SECONDS = 10
# How often the check reads ping's output while it waits for a reply, in seconds: `0.05`.
PING_POLL_SECONDS = 0.05
# How long ping is given to end after it is told to, in seconds, before it is killed: `5`.
PING_STOP_SECONDS = 5
# The name of the card-hold check, as the file that keeps ping's output names it (FOLDER_PREFIX_FORMAT): `card-hold`.
CARD_HOLD_STEP = "card-hold"
# The longest gap between two replies to the pings, in milliseconds, that may span part of a hold: `500`. On next4 and
# next5, a kernel whose core 0 makes its own card calls shows 1987 and 2023 ms, about CARD_HOLD_MS, and one that hands
# them to core 3 shows 29 and 26 ms, so the bound lies far from both.
REPLY_GAP_MS_MAX = 500
# Milliseconds in a second: `1000`.
MILLISECONDS_PER_SECOND = 1000
# A reply to a ping: when it arrived, in seconds since the epoch on the Mac's clock, its sequence number, and its round
# trip in milliseconds.
PingReply = collections.namedtuple("PingReply", "received sequence milliseconds")
# What the pings showed over the holds of the card-hold check: the longest gap between two replies that spans part of a
# hold, and the longest round trip of a ping under way during a hold, both in milliseconds, the round trip None where no
# ping was answered during a hold; and the pings sent during a hold that got no reply.
HoldPings = collections.namedtuple("HoldPings", "gap_ms rtt_ms lost")

# The test build's route that has the core that writes the log file wait before its next piece, the milliseconds in its
# query under LOG_HOLD_MS_KEY (`POST /api/test/log-hold?ms`, interface/admin-test/test_routes.hpp), and the reason it
# refuses a hold while that core has not taken the one asked for before.
LOG_HOLD_ROUTE = "/api/test/log-hold"
LOG_HOLD_MS_KEY = CARD_HOLD_MS_KEY
REASON_LOG_HOLD_PENDING = "test.log-hold-pending"
# The milliseconds each hold of the log-hold check lasts: `2000`, the most the route takes (kLogHoldMsMax in
# interface/admin-test/test_machine.hpp).
LOG_HOLD_MS = 2000
# The shortest hold the route takes, which the check asks for after the last round: `1` (kLogHoldMsMin). The route
# accepts it only where the last hold of a round was taken.
LOG_HOLD_MS_MIN = 1
# The holds the log-hold check asks for, one after the other: `3`.
LOG_HOLD_ROUNDS = 3
# The seconds the check waits after a hold's length before it asks again: `1`. The hold begins once the line the route
# logs reaches the file, which takes a moment after the request, and the margin covers that moment.
LOG_HOLD_MARGIN_SECONDS = 1.0
# The time between two samples of the recording the log-hold check makes, in microseconds: `10000`. The check reads the
# marks of the recording and no samples, so a long period keeps the rings of the cores from filling with samples.
LOG_HOLD_PROFILE_PERIOD_US = 10000
# The name of the step the emulator records for each frame it shows (kMarkNames[Mark::NextFrame] in host/profiler.hpp),
# as a recording's header names it.
NEXT_FRAME_MARK_NAME = "NeXT frame"
# The longest gap between two begins of NEXT_FRAME_MARK_NAME, in milliseconds, that the log-hold check lets pass: `1000`,
# half of LOG_HOLD_MS. A frame that waited for the held write shows a gap of the whole hold, and a Pi whose HDMI is
# unplugged shows about two frames a second, so its gaps of about 500 ms stay under it.
FRAME_GAP_MS_MAX = 1000
# What the frames of a recording show: how many begins of NEXT_FRAME_MARK_NAME the recording holds, and the longest and
# the second longest gap between two of them in a row, in milliseconds (0 where fewer gaps exist).
FrameGaps = collections.namedtuple("FrameGaps", "frames longest_ms second_ms")
# What every route of the admin's list of files begins with, followed by an entry's name: `/api/file/`
# (kListedFileRoutePrefix in interface/admin-listed-files/listed_files.hpp).
LISTED_FILE_ROUTE_PREFIX = "/api/file/"
# The entry of the settings file, the one the listed-files check sends its refused uploads to.
SETTINGS_ENTRY = "settings"
# The entry of the emulator's configuration, `previous.cfg`, which the machine-roms check reads and puts back.
EMULATOR_CONFIG_ENTRY = "emulator-config"
# The entries of the list that POST replaces, each with the name its download gives the file: the file's own name on
# the card, without a folder (ListedFiles() in interface/admin-listed-files/listed_files.cpp, file_name in
# interface/admin-listed-files/listed_file_store.hpp, kPaths in boards/raspberry-pi/admin/card_listed_file_store.cpp).
LISTED_UPLOADS = ((SETTINGS_ENTRY, "previously.cfg"), (EMULATOR_CONFIG_ENTRY, "previous.cfg"),
                  ("saved-machines", "previously-machines.json"), ("wifi", "wpa_supplicant.conf"))
# The entries POST does not replace, likewise: the NeXTdimension ROM, which POST /api/dimension-rom installs from the
# kernel's pinned image (interface/admin-listed-files/dimension_rom_routes.cpp), and the two logs.
LISTED_DOWNLOADS = (("dimension-rom", "ND_step1_v43.BIN"), ("log", "previously.log"),
                    ("log-older", "previously.log.old"))
# The largest upload the settings file takes: `10919` bytes, the most the kernel reads of it (kSettingsFileBytesMax in
# core/settings/settings_table.hpp); one byte more is refused with HTTPStatus.REQUEST_ENTITY_TOO_LARGE.
SETTINGS_UPLOAD_BYTES_MAX = 10919
# The entry of the NeXTdimension ROM, whose POST the listed-files check sends a whole ROM's size to.
DIMENSION_ROM_ENTRY = "dimension-rom"
# The size of the NeXTdimension ROM: `131072` bytes, 128 KiB (kDimensionRomBytes in
# interface/admin-listed-files/listed_files.hpp). A POST of it to DIMENSION_ROM_ENTRY is refused with
# HTTPStatus.REQUEST_ENTITY_TOO_LARGE and REASON_TOO_LARGE by the admin's frame, as it is above the 64 KiB any request's
# body may hold (kBodyBytesMax in interface/admin-frame/request.hpp).
DIMENSION_ROM_BYTES = 128 * 1024
# What the listed-files check fills an upload above SETTINGS_UPLOAD_BYTES_MAX with: `#`, which begins a comment in the
# settings file, so even an upload the admin wrongly took would leave a file the kernel reads as empty until the check
# puts the Pi's own file back.
OVERSIZED_UPLOAD_FILL = b"#"
# What the listed-files check adds to each file it uploads, so the upload differs from the file on the card: `\r\n`,
# an empty line. The kernel reads these files as it starts, and the check puts each one back before it ends.
UPLOAD_MARK = b"\r\n"
# Requests that name no entry of the list, each signed in and each refused with HTTPStatus.NOT_FOUND and
# REASON_NOT_FOUND, for GET and for POST: the admin's password file, the kernels, a way out of the list's folder
# written as it is and percent-encoded, an entry's name in other letters or with a slash after it, and a name the list
# does not hold. ListedFileAt() in listed_files.cpp compares the path byte for byte and decodes nothing.
OUTSIDE_LIST_NAMES = ("previously.password", "password", "previously-pi4.img", "previously-pi5.img",
                      "../previously.password", "%2e%2e/previously.password", "Settings", "settings/", "nothing")
# The reasons the listed-files check reads (interface/admin-frame/reasons.hpp): a route the admin does not have, a
# body it cannot read, and one too large for the route.
REASON_NOT_FOUND = "request.not-found"
REASON_UNREADABLE = "request.unreadable"
REASON_TOO_LARGE = "request.too-large"
# The header field that names a download's file, and what its value is, `attachment; filename="NAME"`
# (kDispositionField and kAttachmentStart in interface/admin-listed-files/listed_file_routes.cpp).
DISPOSITION_FIELD = "Content-Disposition"
DISPOSITION_PATTERN = re.compile(r'^attachment; filename="([^"]*)"$')
# The route that writes a machine into `previous.cfg` (kPathMachine in interface/admin-machine/configuration_routes.cpp).
MACHINE_ROUTE = "/api/machine"
# The machine the machine-roms check changes to: `nextcube`, the plain NeXTcube of the admin's catalogue
# (kCatalogue in interface/admin-machine/machine_catalogue.hpp). Any machine does, as the change takes the ROM keys out
# whatever it writes, and the check puts the Pi's own file back.
MACHINE_CHANGE_TARGET = "nextcube"
# The reason of a machine written that the NeXT now starts as (kReasonMachineRunning in
# interface/admin-frame/reasons.hpp).
REASON_MACHINE_RUNNING = "machine.running"
# The ROM keys a machine change takes out of `previous.cfg`, as a section and the prefix of its keys: every `szRom`
# key of `[ROM]` and every `szRomFileName` key of `[Dimension]`. The machine-roms check compares the kernel against
# this copy of kRomKeys (core/settings/config_text.hpp), which follows the Python admin's `forget_roms()`
# (admin/previously/config.py).
ROM_KEY_PREFIXES = (("ROM", "szRom"), ("Dimension", "szRomFileName"))
# How the machine-roms check reads `previous.cfg`: `latin-1`, which takes every byte, so a byte that is not UTF-8
# cannot stop the check.
CONFIG_ENCODING = "latin-1"
# The capability that says the admin has the Terminal's route, GET terminal_client.TERMINAL_PATH, as it has while the
# NeXT's network runs on SLiRP (`Capabilities::Terminal()` in interface/admin-frame/capabilities.hpp): `terminal`.
TERMINAL_CAPABILITY = "terminal"
# previous.cfg's switch of the NeXT's Ethernet, which decides whether SLiRP runs (enet_slirp_start() in
# emulator/previous/network/slirp_calls.cpp), and the two values Previous writes for it (cfgopts.c in
# third_party/previous/src): `bEthernetConnected` in `[Ethernet]`, the only key of that name in the file
# (configuration.c), `TRUE` or `FALSE`, which it reads in any case.
ETHERNET_KEY = "bEthernetConnected"
ETHERNET_ON = "TRUE"
ETHERNET_OFF = "FALSE"
# The switch's line in previous.cfg, as Previous writes it: `bEthernetConnected = TRUE`. Group 1 is what comes before
# the value, group 2 the value.
ETHERNET_LINE = re.compile(rb"^(%s\s*=\s*)(\w+)[ \t]*$" % ETHERNET_KEY.encode("ascii"), re.MULTILINE)
# The user the terminal check signs in as: `me`, which the test Pis' NeXTSTEP signs in without a password, as next4
# did on 2026-11-26.
TERMINAL_LOGIN = "me"
# The size the check's Terminal opens with, in rows and columns, and the one it is resized to: `24` by `80`, the size
# NeXTSTEP's tty starts at, and `30` by `100`.
TERMINAL_ROWS = 24
TERMINAL_COLUMNS = 80
TERMINAL_RESIZED_ROWS = 30
TERMINAL_RESIZED_COLUMNS = 100
# How the end of csh's prompt reads, `previous> ` on next4 (2026-11-26), the host's name before it: `> `. The banner
# and the login prompt before it hold none.
TERMINAL_PROMPT_END = b"> "
# The command that has NeXTSTEP's tty say its size, and how it answers: `stty size`, `24 80` between two line ends.
TERMINAL_SIZE_COMMAND = b"stty size\r"
TERMINAL_SIZE_ANSWER = b"\r\n%d %d\r\n"
# The command whose output says that the shell ran it, with a token of TERMINAL_TOKEN_BYTES random bytes: the quotes
# keep the echo of the typed line from holding the answer, `prvsly-terminal-` and the token.
TERMINAL_ECHO_COMMAND = b'echo "prvsly"-terminal-%s\r'
TERMINAL_ECHO_ANSWER = b"prvsly-terminal-%s"
TERMINAL_TOKEN_BYTES = 4
# What ends the shell, after which the NeXT's end closes and the admin closes the Terminal with
# TERMINAL_CLOSE_GOING_AWAY (kCloseGoingAway in interface/admin-http/websocket_frame.hpp): `logout`, `1001`.
TERMINAL_LOGOUT = b"logout\r"
TERMINAL_CLOSE_GOING_AWAY = 1001
# The code the admin closes a Terminal with once the session that opened it ended, by a sign-out or a new password
# (kClosePolicy in interface/admin-http/websocket_frame.hpp, TerminalRoutes::Tick() in
# interface/admin-terminal/terminal_routes.cpp): `1008`.
TERMINAL_CLOSE_POLICY = 1008
# The seconds within which a sign-out has to close the Terminal its session opened, counted from the admin's answer
# to it: `1`, as docs/guide.md promises it.
TERMINAL_SIGN_OUT_SECONDS = 1
# The line the admin logs once a Terminal ended, after the client's address (kLogEnded in
# interface/admin-terminal/terminal_channel.cpp): `terminal ended 1001`.
TERMINAL_ENDED_LINE = "terminal ended %d"
# The seconds the check gives the handshake, the login up to the prompt, a command's answer, the close after logout
# and the log line after it: `10`, `60`, `10`, `15` and `10`. The prompt came within 20 s of the greeting on next4.
TERMINAL_OPEN_SECONDS = 10
TERMINAL_LOGIN_SECONDS = 60
TERMINAL_ANSWER_SECONDS = 10
TERMINAL_CLOSE_SECONDS = 15
TERMINAL_LOG_SECONDS = 10
# An Origin that is not the admin's own page, which the admin refuses a Terminal (FromThisPage() in
# interface/admin-frame/origin.hpp, which interface/admin-frame/websocket_admission.hpp asks).
FOREIGN_ORIGIN = "http://example.invalid"
# The reasons the admin refuses a Terminal with (interface/admin-frame/reasons.hpp): another page's, a second at once,
# and no route while SLiRP does not run, which is REASON_NOT_FOUND above.
REASON_ANOTHER_ORIGIN = "request.another-origin"
REASON_TOO_MANY_STREAMS = "stream.too-many"


class CheckFailed(testloop.TestLoopError):
    """A check whose result does not hold, with what it found."""


class EvidenceKept(CheckFailed):
    """A check that failed after it kept the Pi's state and log itself (saved_evidence()) and then changed the Pi, so
    its message says where they are, and after_failed_start() keeps none of the changed Pi beside them."""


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


def card_core(root=testloop.ROOT):
    """The number of the core that writes the log file and runs the card's calls: CARD_CORE_NAME as CORES_HEADER under
    ROOT, the repository's root by default, defines it (header_number()). Raises CheckFailed where the header cannot
    be read or does not define it."""
    return int(header_number(CORES_HEADER, CARD_CORE_NAME, root))


def require_card_core_rests(loads, root=testloop.ROOT):
    """Raises CheckFailed where LOADS, each core's mean load in percent with NeXTSTEP at rest, gives the card core
    (card_core() under ROOT) more than CARD_CORE_RESTING_LOAD_MAX, or gives no load for it."""
    core = card_core(root)
    if core >= len(loads):
        raise CheckFailed("the activity stream gave %d cores' load, none for core %d, which writes the log"
                          % (len(loads), core))
    if loads[core] > CARD_CORE_RESTING_LOAD_MAX:
        raise CheckFailed("core %d, which writes the log and runs the card's calls, has %s %% load with NeXTSTEP at "
                          "rest, more than %s %%" % (core, loads_text([loads[core]]),
                                                     loads_text([CARD_CORE_RESTING_LOAD_MAX])))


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


# The NeXT, what NeXTSTEP shows and the Control Board, from the stream of state events.

def wait_for_state_event(host, holds, seconds, failure):
    """Waits on HOST's stream of state events (events.wait_for_state()) for the first state for which HOLDS, a function
    of the state, is true, and returns that state. The stream sends the state at once when it opens, so a state that
    holds already ends the wait at once. The state events say whether the NeXT runs, what NeXTSTEP shows and whether the
    Control Board shows. It holds one stream for as long as it waits, as the admin keeps few of them (kTestStreamsInAll in
    interface/admin-utcp/system_routes.hpp) and a stream given up in between could go to another watcher. It does not
    extend the lease, so a wait longer than a few minutes goes through wait_on_state_stream().

    A stream that cannot be opened yet is opened again every testloop.POLL_SECONDS until SECONDS are up
    (stream_not_open_yet()): one that gets no answer, as a Pi that just restarted resets some connections, and one the
    admin refuses for want of room while other watchers hold its streams. Each opening is given the time that is left
    in whole seconds, rounded up, so the wait ends within a second of SECONDS. Raises CheckFailed
    (STREAM_FAILURE_FORMAT) with FAILURE, what did not happen, SECONDS and the stream's own reason where no such state
    comes within SECONDS, where the stream ends before one does, where the admin refuses it for any other reason, and
    where it cannot be opened by then. A CheckFailed that HOLDS raises passes through, and so does testloop.NoLease,
    which is no testloop.TestLoopError, from the stream."""
    deadline = time.monotonic() + seconds
    while True:
        try:
            return events.wait_for_state(host, holds, math.ceil(deadline - time.monotonic()))
        except CheckFailed:
            raise
        except testloop.TestLoopError as ended:
            if not stream_not_open_yet(ended) or time.monotonic() + testloop.POLL_SECONDS >= deadline:
                raise CheckFailed(STREAM_FAILURE_FORMAT % (failure, seconds, ended)) from None
            time.sleep(testloop.POLL_SECONDS)


def stream_not_open_yet(error):
    """Whether ERROR, a testloop.TestLoopError from opening the stream of state events, says it may open on a later
    try: testloop.NoAnswer, and a testloop.Refused for want of room (REASON_TOO_MANY_STREAMS), as the admin keeps few
    streams (kTestStreamsInAll and kTestStreamsPerSource in interface/admin-utcp/system_routes.hpp) and one opens
    once another watcher closes its own."""
    if isinstance(error, testloop.NoAnswer):
        return True
    return isinstance(error, testloop.Refused) and error.reason == REASON_TOO_MANY_STREAMS


def wait_on_state_stream(host, who, holds, seconds, failure):
    """Waits on HOST's stream of state events as wait_for_state_event() does, with HOLDS, SECONDS and FAILURE, and
    keeps WHO's lease of HOST while it waits (lease_kept()), so it ends with its result before tests/pi/pilock.py run
    stops the command, however long SECONDS is. Returns the state that holds, and raises what wait_for_state_event()
    raises, and testloop.NoLease from the lease."""
    with lease_kept(host, who):
        return wait_for_state_event(host, holds, seconds, failure)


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
    """Whether STATE, the structured state or a state event's, says the Control Board shows (MENU_MEMBER). Raises CheckFailed
    for a kernel whose state does not say."""
    shown = state.get(MENU_MEMBER)
    if not isinstance(shown, bool):
        raise CheckFailed("the NeXT's state does not say whether the Control Board shows: the kernel gives no %s"
                          % MENU_MEMBER)
    return shown


def wait_for_menu(host, shown, seconds=MENU_WAIT_SECONDS):
    """Waits on HOST's stream of state events until it says the Control Board shows, where SHOWN, or no longer shows, where
    not (wait_for_state_event()). Raises CheckFailed after SECONDS, and at once for a kernel whose events do not say
    (menu_shown()). The wait does not extend the lease, as SECONDS is a few minutes at most and run_check() extends it
    before each check."""
    wait_for_state_event(host, lambda state: menu_shown(state) == shown, seconds,
                         "the Control Board did not show" if shown else "the Control Board did not close")


def require_nextstep_without_menu(host):
    """Raises CheckFailed where HOST's structured state says the Control Board shows, or that the NeXT does not run in
    NeXTSTEP with no dialog of Previous's, so a check that opens the menu presses no key where the NeXT is elsewhere."""
    state = testloop.system_state(host)
    if menu_shown(state):
        raise CheckFailed("the Control Board shows already")
    previous = state.get(testloop.PREVIOUS_MEMBER, {})
    if not testloop.next_running(state) or previous.get(testloop.DIALOG_MEMBER) != testloop.NO_DIALOG:
        raise CheckFailed("the NeXT does not run in NeXTSTEP: running %s, dialog %s"
                          % (previous.get(testloop.RUNNING_MEMBER), previous.get(testloop.DIALOG_MEMBER)))


def escape_until_closed(host):
    """Closes the Control Board on HOST, showing with any panels open, by Escapes one at a time: each closes the key window,
    and the one after the last panel closes the menu (MenuInput::PanelKey() and MenuInput::MenuKey() in
    interface/f12/menu_input.cpp). After each the structured state is read every ESCAPE_POLL_SECONDS for up to
    ESCAPE_WAIT_SECONDS, so no Escape goes to NeXTSTEP once the menu has closed. Raises CheckFailed where the menu
    still shows after ESCAPES_TO_CLOSE_MAX."""
    for _ in range(ESCAPES_TO_CLOSE_MAX):
        testloop.key(host, testloop.USAGE_ESCAPE)
        deadline = time.monotonic() + ESCAPE_WAIT_SECONDS
        while time.monotonic() < deadline:
            if not menu_shown(testloop.system_state(host)):
                return
            time.sleep(ESCAPE_POLL_SECONDS)
    raise CheckFailed("the Control Board still showed after %d Escapes" % ESCAPES_TO_CLOSE_MAX)


def open_menu_alone(host):
    """Opens the Control Board on HOST alone, with no panel open and no entry lit, and returns once the state events say it
    shows (wait_for_menu()). The menu must not show before.

    F12 opens the menu as it was left: with the panels that were open as it closed, the key window in front with its
    focus where it was, or alone with no entry lit (MenuInput::Open() in interface/f12/menu_input.cpp). So F12 opens
    it, Escapes close the panels and then the menu (escape_until_closed()), and F12 opens it alone. Raises CheckFailed
    where the menu does not show or does not close."""
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, True)
    escape_until_closed(host)
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, True)


def close_menu(host):
    """Closes the Control Board on HOST with F12, which closes it wherever its focus is (MenuInput::Key() in
    interface/f12/menu_input.cpp), and waits until the state events say it no longer shows (wait_for_menu()).
    Raises CheckFailed where it still shows after MENU_WAIT_SECONDS."""
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, False)


def menu_closed(host):
    """Closes the Control Board on HOST after a step of a check that failed, where the structured state says it shows
    (close_menu()), and says how that went, as a clause of the failure's message."""
    try:
        if not menu_shown(testloop.system_state(host)):
            return "the Control Board does not show"
        close_menu(host)
    except testloop.TestLoopError as failure:
        return "the Control Board could not be closed: %s" % failure
    return "the Control Board was closed"


def keys_to_tone(tabs, focus=None):
    """The keys, as USB HID usages in the order they are pressed, that give the focus to the Sound panel's control TABS
    Tabs from the panel's first control.

    From the Control Board shown alone with no entry lit, where FOCUS is None, the default: the keys that open its entry
    Sound... with the focus on the panel's first control (testloop.keys_to_open(), testloop.ENTRY_SOUND), and TABS
    Tabs. From the panel with the focus FOCUS Tabs from its first control, not more than TABS: the Tabs between the
    two."""
    if focus is None:
        return testloop.keys_to_open(testloop.ENTRY_SOUND) + [testloop.USAGE_TAB] * tabs
    return [testloop.USAGE_TAB] * (tabs - focus)


def keys_to_new_password():
    """The keys, as USB HID usages in the order they are pressed, that give the focus to the Administration panel's
    entry New Password from the Control Board shown alone with no entry lit: the keys that open its entry
    Administration... with the focus on the panel's first control (testloop.keys_to_open(),
    testloop.ENTRY_ADMINISTRATION), and testloop.TABS_TO_NEW_PASSWORD Tabs."""
    return testloop.keys_to_open(testloop.ENTRY_ADMINISTRATION) + [testloop.USAGE_TAB] * testloop.TABS_TO_NEW_PASSWORD


def keys_to_set_password(typed, repeated):
    """The keys, as USB HID usages in the order they are pressed, that set the admin password from the Administration
    panel with the focus on New Password (keys_to_new_password()): TYPED typed into New Password
    (testloop.typing_usages()), Return, which goes on to Repeat Password (MenuInput::ControlKey() in
    interface/f12/menu_input.cpp), REPEATED typed into it, Tab to Set Password..., Space, which asks first with Cancel
    focused, Tab to the button that sets it, and Space, which answers yes (MenuInput::QuestionKey() there). Return
    presses nothing in the question. Raises testloop.TestLoopError where either text holds a character no key types
    alone."""
    return (testloop.typing_usages(typed) + [testloop.USAGE_RETURN] + testloop.typing_usages(repeated)
            + [testloop.USAGE_TAB, testloop.USAGE_SPACE, testloop.USAGE_TAB, testloop.USAGE_SPACE])


def press_keys(host, usages):
    """Presses the keys USAGES on HOST one after the other: each a USB HID usage, pressed alone (testloop.key()), or a
    Shifted one, pressed with Shift held (testloop.key_with_shift())."""
    for usage in usages:
        if isinstance(usage, Shifted):
            testloop.key_with_shift(host, usage.usage)
        else:
            testloop.key(host, usage)


def open_menu_with_pointer_home(host):
    """Opens the Control Board on HOST alone (open_menu_alone()) and takes its pointer into the top left corner of its
    picture with one move by HOME_DISTANCE left and up, as the menu keeps its pointer inside its picture
    (Pointer::MoveTo() in interface/f12/menu_pointer.cpp), away from every control and note of a panel."""
    open_menu_alone(host)
    testloop.mouse(host, -HOME_DISTANCE, -HOME_DISTANCE, NO_BUTTON)


# Circle's scheduler, from the structured state.

def scheduler_calls(state):
    """The yields, sleeps and waits for a set event Circle's scheduler took from a core other than 0 since the Pi
    started, as the structured STATE counts them (SCHEDULER_CALLS_MEMBER in KERNEL_MEMBER). Raises CheckFailed for a
    kernel whose state does not count them."""
    kernel = state.get(KERNEL_MEMBER)
    calls = kernel.get(SCHEDULER_CALLS_MEMBER) if isinstance(kernel, dict) else None
    if isinstance(calls, bool) or not isinstance(calls, int):
        raise CheckFailed("the structured state does not count the calls Circle's scheduler took from another core: "
                          "the kernel gives no %s" % SCHEDULER_CALLS_MEMBER)
    return calls


def wait_for_quiet(host):
    """Waits until NeXTSTEP on HOST has run at full speed for QUIET_SECONDS, and returns the seconds it waited.

    The structured state is read every QUIET_POLL_SECONDS, and each step from one reading to the next counts as quiet
    where its speed (shares_between(), percent()) lies within QUIET_TOLERANCE of PERCENT. NeXTSTEP counts as quiet once
    every step over the last QUIET_SECONDS, by the machine's own clock, was. The emulator holds the NeXT at full speed
    whenever it has time to spare, and leaves it while NeXTSTEP is busy: below it while it cannot keep up, and above it
    while it makes up for the time it lost, so a slow stretch and the catching up after it come to full speed over any
    window that holds both, and only each step on its own tells them from quiet.

    Raises CheckFailed where NeXTSTEP has not run at full speed for QUIET_SECONDS within QUIET_WAIT_SECONDS, with the
    speed of its last step, and where a reading has no speed or the NeXT started again (shares_between())."""
    started = time.monotonic()
    window = QUIET_SECONDS * MICROSECONDS_PER_SECOND
    previous = testloop.system_state(host)
    quiet_since = speed_reading(previous)[UPTIME_MEMBER]
    speed = None
    while time.monotonic() - started < QUIET_WAIT_SECONDS:
        time.sleep(QUIET_POLL_SECONDS)
        latest = testloop.system_state(host)
        speed = percent(shares_between(previous, latest)[0])
        now = speed_reading(latest)[UPTIME_MEMBER]
        if abs(speed - PERCENT) > QUIET_TOLERANCE:
            quiet_since = now
        elif now - quiet_since >= window:
            return time.monotonic() - started
        previous = latest
    last = "" if speed is None else "; its last second ran at %d%%" % speed
    raise CheckFailed("NeXTSTEP on %s did not run at full speed for %d s within %d s%s"
                      % (host, QUIET_SECONDS, QUIET_WAIT_SECONDS, last))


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


def panel_frame(ppm):
    """The frame of the Control Board's panel in the screenshot PPM, the menu's picture, as (left, top, right, bottom), or
    None where no panel is open. The panel's black frame line (DrawFrameLine() in interface/nextstep/frame.cpp) is the
    first title bar of the picture (title_bar()), looked for across all of it, as the menu's picture has no dock, and
    the menu's own is narrower than TITLE_BAR_MIN. Its height is that of the frame's left edge (window_height())."""
    width, _, _ = screens.picture(ppm)
    bar = title_bar(ppm, width)
    if bar is None:
        return None
    left, top, bar_width = bar
    return left, top, left + bar_width, top + window_height(ppm, left, top)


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
    """The part of the screenshot PPM left of the dock, which the checks compare: all of a picture no wider than the
    dock's first column. The Control Board's picture, from 800 by 600 to 1120 by 832 pixels (MenuArea() in
    interface/f12/menu_area.hpp), has no dock, and right of that column it shows only its desk: its menu and panels
    stand at its left, and an attention panel moved to its middle ends before it."""
    width, height, _ = screens.picture(ppm)
    return crop(ppm, (0, 0, min(width, DOCK_LEFT), height))


# The pointer and the mouse.

def pause_between_moves():
    """The pause after each of move()'s requests where it is given no other: MOUSE_PAUSE_SECONDS, from the answer on."""
    time.sleep(MOUSE_PAUSE_SECONDS)


class Pace:
    """Spaces requests PERIOD seconds apart, counted from the moment it is made, as move()'s pause.

    The request after the Nth waits until N periods have passed since then, and goes at once where they have, so the
    requests after a slow answer make up for it, and they keep PERIOD on average for as long as the answers take less.
    CLOCK and SLEEP are time.monotonic and time.sleep, or a test's stand-ins. REQUESTS counts the requests it spaced,
    from 0."""

    def __init__(self, period, clock=time.monotonic, sleep=time.sleep):
        """A pace of PERIOD seconds, above 0, from now by CLOCK."""
        self.period = period
        self.requests = 0
        self._clock = clock
        self._sleep = sleep
        self._started = clock()

    def __call__(self):
        """Counts a request that was just answered, and waits until the time of the next."""
        self.requests += 1
        wait = self._started + self.requests * self.period - self._clock()
        if wait > 0:
            self._sleep(wait)

    def rate(self):
        """The requests a second it spaced since it was made: 1 / PERIOD where every answer came within its period, and
        fewer where the answers took longer on average; 0 before any time has passed."""
        elapsed = self._clock() - self._started
        return self.requests / elapsed if elapsed > 0 else 0


def move(host, dx, dy, buttons=NO_BUTTON, step=MOUSE_STEP, pause=pause_between_moves):
    """Moves HOST's pointer by DX, DY in the mouse's units, STEP at most a request, holding BUTTONS, and calls PAUSE
    after each request: pause_between_moves() by default, or a Pace, which spaces the requests at its period."""
    while dx or dy:
        part_x = max(-step, min(step, dx))
        part_y = max(-step, min(step, dy))
        testloop.mouse(host, part_x, part_y, buttons)
        dx -= part_x
        dy -= part_y
        pause()


def home_on_workspace(host):
    """Takes HOST's pointer into the top left corner of the NeXTSTEP screen testloop.screenshot() shows: by
    HOME_DISTANCE right and down, by HOME_DISTANCE up, and by HOME_DISTANCE left.

    NeXTSTEP keeps the pointer on its displays. With a NeXTdimension running, the cube's own display stands above the
    one testloop.screenshot() shows, which lies below it and further right (next5, 2026-12-06), so the top left corner
    of all displays is the cube's. The bottom right corner of all of them is the NeXTdimension's, nothing stands above
    its right end, and its top row leads left to its top left corner. From there pointer_to()'s first move goes right
    and down, and one that goes too far stops at the NeXTdimension display's right or bottom edge. A move up from its
    bottom left corner that goes too far ends on the cube's display: 1367 units up toward the Workspace's File item
    went 854 pixels on next5 (2026-12-06), past the 830 there were. Without a NeXTdimension the moves stay on the one
    display."""
    move(host, HOME_DISTANCE, HOME_DISTANCE, step=HOME_STEP)
    move(host, 0, -HOME_DISTANCE, step=HOME_STEP)
    move(host, -HOME_DISTANCE, 0, step=HOME_STEP)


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
    """Takes HOST's pointer from the top left corner of NeXTSTEP's screen (home_on_workspace()) to the File Viewer's
    title bar (pointer_to()). Returns the screenshot with the pointer there, the bar (left, top, width) and the
    pointer's tip. Raises CheckFailed where there is no title bar or the pointer does not get there."""
    home_on_workspace(host)
    home = testloop.screenshot(host)
    bar = title_bar(home)
    if bar is None:
        raise CheckFailed("no title bar on the screen: a File Viewer has to be open on the Workspace")
    after, tip, _ = pointer_to(host, home, pointer_target(bar), folder)
    return after, bar, tip


def pointer_to(host, home, target, folder, slack=POINTER_SLACK, first_scale=(FIRST_POINTER_SCALE, FIRST_POINTER_SCALE)):
    """Takes HOST's pointer from the top left corner, where it is in the screenshot HOME, to TARGET, (x, y), in up to
    POINTER_MOVES moves, each by the pixels still to go over the pixels a mouse unit moved it so far, which start at
    FIRST_SCALE, (across, down). Returns the screenshot with the pointer there, its tip, and the pixels a unit moved it, as
    (across, down). Raises CheckFailed where the pointer does not move or does not get within SLACK of TARGET (near()),
    POINTER_SLACK by default.

    Each move's screenshot is compared with HOME, never with the one before the move: the box of the pointer's old tip
    is left out of a comparison, and a pointer that moved by little lies wholly inside it, so only its outline over a
    black title bar would show, and nothing outside the box. The differences are files in FOLDER."""
    home_tip = tip = (0, 0)
    scale = list(first_scale)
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
        if near(tip, target, slack):
            return after, tip, tuple(scale)
    raise CheckFailed("the pointer came to %s, not to %s" % (tip, target))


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


def settled_screenshot(host, folder, away_from=None):
    """HOST's screen once NeXTSTEP has drawn: the first of two screenshots in a row that agree left of the dock, taken
    one after the other from the start. With AWAY_FROM, a title bar's (left, top) before a drag, only screenshots whose
    first title bar (title_bar()) lies elsewhere count, so that two pictures from before NeXTSTEP moved the window do
    not pass for a settled screen. The differences are files in FOLDER.

    Raises CheckFailed where no two agree within SETTLE_WAIT_SECONDS, or, with AWAY_FROM, where the title bar is still
    there by then."""
    deadline = time.monotonic() + SETTLE_WAIT_SECONDS
    picture = None
    while time.monotonic() < deadline:
        again = testloop.screenshot(host)
        bar = title_bar(again) if away_from is not None else None
        if bar is not None and bar[:2] == tuple(away_from):
            picture = None
            continue
        if picture is not None and differences(screen_only(picture), screen_only(again), folder)[0] == 0:
            return picture
        picture = again
    if away_from is not None and picture is None:
        raise CheckFailed("the window did not move from %d,%d within %d s"
                          % (away_from[0], away_from[1], SETTLE_WAIT_SECONDS))
    raise CheckFailed("the screen kept changing for %d s after the mouse; pictures in %s"
                      % (SETTLE_WAIT_SECONDS, folder))


def bring_back(host, folder, bar, ratios, moved_from):
    """Drags HOST's File Viewer on, after the way back, until its title bar is at BAR, (left, top, width), where it was
    before the drag, or BRING_BACK_TRIES drags have been made. Each drag is by the pixels the bar is still off,
    converted with RATIOS, the pixels a mouse unit moved the window in the first drag (pixels_per_unit()), and is
    followed by a settled screenshot (settled_screenshot()) in FOLDER. The first of them, after the way back, counts
    only once the bar has left MOVED_FROM, its (left, top) before the way back; the later ones do not ask for a move,
    as a drag by a pixel or two may move the window by none. Returns the bar's last position as (left, top), which is
    not BAR's where the tries ran out. Raises CheckFailed where the title bar is gone."""
    for attempt in range(BRING_BACK_TRIES + 1):
        back = title_bar(settled_screenshot(host, folder, moved_from if attempt == 0 else None))
        if back is None:
            raise CheckFailed("the title bar is gone after the way back; pictures in %s" % folder)
        remaining = (bar[0] - back[0], bar[1] - back[1])
        if remaining == (0, 0) or attempt == BRING_BACK_TRIES:
            return back[0], back[1]
        drag(host, *return_units(remaining, ratios))


# The numbers a kernel built from this tree has.

def header_number(header, name, root=testloop.ROOT):
    """The number the constant NAME has as HEADER under ROOT, the repository's root by default, defines it
    (HEADER_NUMBER_FORMAT), as a float. Raises CheckFailed where the header cannot be read or does not define NAME so."""
    path = os.path.join(root, header)
    definition = re.compile(HEADER_NUMBER_FORMAT % re.escape(name))
    try:
        with open(path, encoding="utf-8") as text:
            found = definition.search(text.read())
    except OSError as error:
        raise CheckFailed("%s could not be read from %s: %s" % (name, path, error)) from error
    if found is None:
        raise CheckFailed("%s does not define %s as `%s`" % (path, name, definition.pattern))
    return float(found.group(1))


def power_off_answer_seconds(root=testloop.ROOT):
    """How long the poweroff request may take to be answered, and the longest a read of it may wait, in seconds: the
    kiosk's wait for a NeXT younger than BOOTED_AFTER_NAME, NeXTSTEP's SHUTDOWN_WAIT_NAME to switch itself off, both
    from their headers under ROOT (header_number()), and POWER_OFF_ANSWER_MARGIN_SECONDS. Raises CheckFailed where a
    header does not define its number."""
    return (header_number(KIOSK_HEADER, BOOTED_AFTER_NAME, root)
            + header_number(NEXT_SHUTDOWN_HEADER, SHUTDOWN_WAIT_NAME, root) + POWER_OFF_ANSWER_MARGIN_SECONDS)


# The tones of the Control Board's Sound panel.

def tone_seconds(root=testloop.ROOT):
    """How long a tone plays, in whole seconds: TONE_SECONDS_NAME as TONE_HEADER under ROOT, the repository's root by
    default, defines it (header_number()). Raises CheckFailed where the header cannot be read or does not define it."""
    return int(header_number(TONE_HEADER, TONE_SECONDS_NAME, root))


def tone_lines(log, next_way):
    """How many lines of LOG, the Pi's log since its start, say that a tone began (TONE_LINE): those of the tone played
    the NeXT's way where NEXT_WAY, and those of the tone played straight to the output where not."""
    matches = (TONE_LINE.search(line) for line in log.splitlines())
    return sum(1 for match in matches if match is not None and (match.group(2) is not None) == next_way)


def output_in_use(log):
    """The name of the output the Pi's sound plays on, from LOG, the Pi's log since its start: the name in the last line
    the sound logs as it starts an output (OUTPUT_LINE), as a USB sound device plugged in or removed starts another, or
    NO_OUTPUT where the log has no such line."""
    names = [match.group(1) for match in (OUTPUT_LINE.search(line) for line in log.splitlines()) if match is not None]
    return names[-1] if names else NO_OUTPUT


def require_tone_held(tone, added, seconds, length, changed, folder):
    """Raises CheckFailed, naming FOLDER, which keeps the pictures, where TONE, a Tone, did not hold.

    It holds where ADDED, the lines of TONE (tone_lines()) that the Pi's log since its start holds more than before
    Space, is one, so the tone began; where SECONDS, the time from Space until the picture taken while the tone played
    was in, is not above LENGTH, the tone's seconds (tone_seconds()), so the picture was taken before the tone ended;
    and where CHANGED, the pixels in which that picture differs from the one before Space, is not 0, as a pointer that
    stays where it was while the tone plays leaves the picture as it was."""
    if added != 1:
        raise CheckFailed("%s: the Pi's log holds %d new lines of its tone after Space, not one; pictures in %s"
                          % (tone.label, added, folder))
    if seconds > length:
        raise CheckFailed("%s: the picture while the tone played came %.1f s after Space, later than the tone's %d s, "
                          "so it may show the menu after the tone; pictures in %s" % (tone.label, seconds, length, folder))
    if changed == 0:
        raise CheckFailed("%s: the picture while the tone played is the one before Space, so the pointer did not follow "
                          "the mouse; pictures in %s" % (tone.label, folder))


def play_tone(host, folder, tone, length):
    """Plays TONE, a Tone whose button has the focus in the Control Board's Sound panel on HOST, and moves the pointer while
    it plays. Returns its part of the tone check's line: the output the sound plays on (output_in_use()), the pixels
    that changed with their box, and the seconds from Space to the picture taken while the tone played.

    The screen before is a settled screenshot (settled_screenshot()), and the tone's lines in the Pi's log since its
    start are counted then (tone_lines()). The time is taken just before Space, so the tone cannot have begun earlier.
    The pointer moves TONE_MOVE_UNITS to the right in one request at once after Space, and one screenshot follows. The
    two pictures are compared left of the dock (screen_only(), differences()) in FOLDER, which keeps them. The check
    then waits until LENGTH seconds, the tone's length (tone_seconds()), have passed since Space: the admin says nothing
    of a tone that plays, so that length is what the wait has. The pointer goes back by TONE_MOVE_UNITS, and the log is
    read again. Raises CheckFailed where the tone did not hold (require_tone_held())."""
    before = settled_screenshot(host, folder)
    lines_before = tone_lines(testloop.log_since_start(host), tone.next_way)
    pressed = time.monotonic()
    testloop.key(host, testloop.USAGE_SPACE)
    testloop.mouse(host, TONE_MOVE_UNITS, 0, NO_BUTTON)
    during = testloop.screenshot(host)
    seconds = time.monotonic() - pressed
    changed, box = differences(screen_only(before), screen_only(during), folder)
    time.sleep(max(0.0, length - (time.monotonic() - pressed)))
    testloop.mouse(host, -TONE_MOVE_UNITS, 0, NO_BUTTON)
    log = testloop.log_since_start(host)
    require_tone_held(tone, tone_lines(log, tone.next_way) - lines_before, seconds, length, changed, folder)
    return "%s on %s: %d pixels changed within %s, the picture %.1f s after Space" % (
        tone.label, output_in_use(log), changed, box, seconds)


# The admin password of the Control Board's Administration panel.

def temporary_passwords(count, original):
    """COUNT passwords drawn with Python's secrets module, which differ from each other and from ORIGINAL, the Pi's own
    password: each TEMPORARY_PASSWORD_SHORTEST to TEMPORARY_PASSWORD_LONGEST characters of
    TEMPORARY_PASSWORD_CHARACTERS, which the admin takes and a key each types. They are kept in memory alone."""
    drawn = []
    while len(drawn) < count:
        length = TEMPORARY_PASSWORD_SHORTEST + secrets.randbelow(
            TEMPORARY_PASSWORD_LONGEST - TEMPORARY_PASSWORD_SHORTEST + 1)
        password = "".join(secrets.choice(TEMPORARY_PASSWORD_CHARACTERS) for _ in range(length))
        if password != original and password not in drawn:
            drawn.append(password)
    return drawn


def wait_for_note(host, note, folder):
    """Waits until HOST's screen shows NOTE, the screens.json entry of a note under New Password, MISMATCH_NOTE or
    CHANGED_NOTE (testloop.wait_for_screen()), for NOTE_WAIT_SECONDS. Raises CheckFailed after them with the screen
    kept in NOTE_PICTURE_FILE of FOLDER, which the failure names."""
    try:
        testloop.wait_for_screen(host, note, NOTE_WAIT_SECONDS)
    except testloop.TestLoopError as failure:
        path = os.path.join(folder, NOTE_PICTURE_FILE)
        testloop.save(path, testloop.screenshot(host))
        raise CheckFailed("%s; the screen in %s" % (failure, path)) from failure


def require_password_unchanged(host, original, kept):
    """Raises CheckFailed where the admin on HOST ended KEPT, the session from before, a Cookie header
    (testloop.signed_in()), or no longer signs in with ORIGINAL, the Pi's own password (testloop.sign_in()), whose new
    session is not kept."""
    if not testloop.signed_in(host, kept):
        raise CheckFailed("the session from before the mismatch ended")
    testloop.sign_in(host, original)


def require_password_changed(host, original, temporary, kept):
    """Raises CheckFailed where the admin on HOST still holds KEPT, the session from before the new password, a Cookie
    header (testloop.signed_in()), still signs in with ORIGINAL, the Pi's own password (testloop.password_refused()), or
    does not sign in with TEMPORARY, the new one (testloop.sign_in()). A new session is not kept."""
    if testloop.signed_in(host, kept):
        raise CheckFailed("the session from before the new password still holds")
    if not testloop.password_refused(host, original):
        raise CheckFailed("the admin still signs in with the original password")
    testloop.sign_in(host, temporary)


def restore_admin_password(host, original, temporary):
    """Sets HOST's admin password back to ORIGINAL, the Pi's own, where it is TEMPORARY, and makes sure ORIGINAL signs
    in, and returns what it did, as a clause of the check's line. A sign-in with TEMPORARY that the admin refuses
    (testloop.REASON_PASSWORD_REFUSED) means the password did not change. Otherwise its session chooses ORIGINAL over
    HTTP (testloop.choose_password()). Either way the requests after it sign in with ORIGINAL again
    (testloop.PASSWORDS, testloop.SESSIONS). Raises testloop.TestLoopError where ORIGINAL does not sign in in the
    end."""
    try:
        try:
            cookie = testloop.sign_in(host, temporary)
        except testloop.Refused as refused:
            if refused.reason != testloop.REASON_PASSWORD_REFUSED:
                raise
            testloop.sign_in(host, original)
            return "the original password was never changed and signs in"
        testloop.choose_password(host, cookie, original)
        testloop.sign_in(host, original)
        return "the original password is set back and signs in"
    finally:
        testloop.PASSWORDS.pop(host, None)
        testloop.SESSIONS.pop(host, None)


def admin_password_restored(host, original, temporary):
    """Sets HOST's admin password back to ORIGINAL after a step of the admin-password check that failed
    (restore_admin_password()) and says how that went, as a clause of the failure's message."""
    try:
        return restore_admin_password(host, original, temporary)
    except testloop.TestLoopError as failure:
        return "the original password could not be set back: %s" % failure


# The checks. Each returns the text of its line and raises CheckFailed where it does not hold.

def check_cores(host):
    """The cores' load, and NeXTSTEP's speed and the i860's share between a reading of the structured state before
    the load is read and one after, with NeXTSTEP as it is, which the checks leave at rest first (QUIET_CHECKS). The
    core that writes the log file has to rest meanwhile (require_card_core_rests())."""
    before = testloop.system_state(host)
    loads = read_cores(host)
    after = testloop.system_state(host)
    require_card_core_rests(loads)
    return "cores %s; %s" % (loads_text(loads), speed_text(shares_between(before, after)))


def setting_value(text, key):
    """The value KEY has in TEXT, the bytes of the settings file (SETTINGS_ROUTE), as text without SETTINGS_LINE_SPACE
    around it, or None where no line sets it. As ReadSettingsFile() in core/settings/settings_table.cpp reads the
    file, a comment line (SETTINGS_COMMENT) and a line without SETTING_SEPARATOR set nothing, and of several lines that
    set KEY the last one counts."""
    name = key.encode("ascii")
    value = None
    for line in text.splitlines():
        line = line.strip(SETTINGS_LINE_SPACE)
        if line.startswith(SETTINGS_COMMENT) or SETTING_SEPARATOR not in line:
            continue
        found, rest = line.split(SETTING_SEPARATOR, 1)
        if found.strip(SETTINGS_LINE_SPACE) == name:
            value = rest.strip(SETTINGS_LINE_SPACE).decode("utf-8", "replace")
    return value


def shown_temperature(text, name, default):
    """The temperature NAME in TEXT, the bytes of the settings file, as its slider in the Cooling panel shows it: the
    value where it is a whole number (WHOLE_NUMBER) from FAN_TEMP_MIN to FAN_TEMP_MAX and DEFAULT otherwise, at the
    nearer of the slider's steps (FanTempChoice() in interface/f12/menu_settings.cpp)."""
    written = setting_value(text, name)
    celsius = default
    if written is not None and WHOLE_NUMBER.fullmatch(written) and FAN_TEMP_MIN <= int(written) <= FAN_TEMP_MAX:
        celsius = int(written)
    steps = (celsius - FAN_TEMP_MIN + FAN_TEMP_STEP // 2) // FAN_TEMP_STEP
    return FAN_TEMP_MIN + steps * FAN_TEMP_STEP


def shown_fan(text):
    """The fan's settings in TEXT, the bytes of the settings file, as the Cooling panel shows them, a Fan (ReadFanSetting()
    in core/cooling/fan_policy.cpp): FAN_ON_OFF where FAN_SETTING says it or FAN_INTERVAL and FAN_HOLD for any other
    value or none; the target, FAN_TARGET_SETTING, with FAN_TARGET_DEFAULT where it is missing, or the switch-on
    temperature where FAN_SETTING is FAN_CONTINUOUS; and the switch-on temperature, FAN_ON_TEMP_SETTING, with
    FAN_ON_TEMP_DEFAULT (shown_temperature())."""
    written = setting_value(text, FAN_SETTING)
    mode = FAN_ON_OFF if written in (FAN_ON_OFF, FAN_INTERVAL) else FAN_HOLD
    on_temp = shown_temperature(text, FAN_ON_TEMP_SETTING, FAN_ON_TEMP_DEFAULT)
    target = shown_temperature(text, FAN_TARGET_SETTING, on_temp if written == FAN_CONTINUOUS else FAN_TARGET_DEFAULT)
    return Fan(mode, target, on_temp)


def mode_temperature(fan):
    """The temperature of FAN, a Fan, that its mode's first slider sets: the target for FAN_HOLD and the switch-on
    temperature for FAN_ON_OFF."""
    return fan.target if fan.mode == FAN_HOLD else fan.on_temp


def turned_fan(fan):
    """The fan's settings one step from FAN, a Fan as the Cooling panel shows it: the other mode, and that mode's
    temperature (mode_temperature()) one FAN_TEMP_STEP higher, or one lower where it is FAN_TEMP_MAX already."""
    mode = FAN_ON_OFF if fan.mode == FAN_HOLD else FAN_HOLD
    celsius = mode_temperature(fan._replace(mode=mode))
    celsius += FAN_TEMP_STEP if celsius < FAN_TEMP_MAX else -FAN_TEMP_STEP
    if mode == FAN_HOLD:
        return fan._replace(mode=mode, target=celsius)
    return fan._replace(mode=mode, on_temp=celsius)


def fan_text(fan):
    """FAN, a Fan, as the settings file says it and the menu check's line names it, its mode and that mode's
    temperature (mode_temperature()): `fan=hold fan_target=60` or `fan=onoff fan_on_temp=65`."""
    name = FAN_TARGET_SETTING if fan.mode == FAN_HOLD else FAN_ON_TEMP_SETTING
    return "%s=%s %s=%d" % (FAN_SETTING, fan.mode, name, mode_temperature(fan))


def keys_to_cooling():
    """The keys, as USB HID usages in the order they are pressed, that open the Cooling panel from the Control Board shown
    alone with no entry lit, on a board with a fan connector: testloop.UPS_TO_COOLING Ups, which light Cooling..., and
    Return, which opens the panel with the focus on its first control, the radio buttons Fan (MenuInput::OpenLit() in
    interface/f12/menu_input.cpp, kFan in interface/f12/menu_structure.cpp). On a board without one the same keys open
    the Administration panel with the focus on its switch Activate Web UI."""
    return [testloop.USAGE_UP] * testloop.UPS_TO_COOLING + [testloop.USAGE_RETURN]


def mode_key(mode):
    """The key, a USB HID usage, that chooses MODE in the Cooling panel's radio buttons Fan with the focus on them,
    whichever is chosen: Down for FAN_ON_OFF, the second button, and Up for FAN_HOLD, the first, as an arrow steps
    through a choice's options and stops at either end (ChoiceStep() in interface/f12/menu_input.cpp). A switch takes
    neither."""
    return testloop.USAGE_DOWN if mode == FAN_ON_OFF else testloop.USAGE_UP


def slider_keys(start, end):
    """The keys, as USB HID usages, that move a fan's temperature slider with the focus on it from START to END, in whole
    degrees Celsius: a Right for each FAN_TEMP_STEP up or a Left for each down."""
    steps = (end - start) // FAN_TEMP_STEP
    return [testloop.USAGE_RIGHT if steps > 0 else testloop.USAGE_LEFT] * abs(steps)


def keys_to_fan(fan, target):
    """The keys, as USB HID usages in the order they are pressed, that turn the Cooling panel's settings from FAN to
    TARGET, both Fans, from the panel with the focus on its radio buttons Fan. A slider takes keys only while its mode
    is chosen (Enabled::FanHold and Enabled::FanOnOff in interface/f12/menu_structure.hpp), so the keys first move
    FAN's mode's temperature (mode_temperature()) to TARGET's: Tab to its slider, the steps (slider_keys()), and Tab
    past the mode's other sliders back to the radio buttons (FAN_SLIDERS). Then they choose TARGET's mode (mode_key())
    and move its temperature the same way."""
    if fan.mode == FAN_HOLD:
        reached = fan._replace(target=target.target)
    else:
        reached = fan._replace(on_temp=target.on_temp)
    keys = [testloop.USAGE_TAB] + slider_keys(mode_temperature(fan), mode_temperature(reached))
    keys += [testloop.USAGE_TAB] * FAN_SLIDERS[fan.mode] + [mode_key(target.mode), testloop.USAGE_TAB]
    return keys + slider_keys(mode_temperature(reached._replace(mode=target.mode)), mode_temperature(target))


def turn_fan(host, usages):
    """Opens the Control Board on HOST alone (open_menu_alone()), opens Cooling... (keys_to_cooling()), presses USAGES there
    and closes the menu with F12 (close_menu()), which saves the settings file where a setting changed (Finish() in
    interface/f12/front/menu_front.cpp), and returns the file's bytes once the save changed them (settled_file()), or
    as they are where they did not change within SAVE_WAIT_SECONDS (SETTINGS_ROUTE)."""
    before = testloop.request(host, SETTINGS_ROUTE)
    open_menu_alone(host)
    press_keys(host, keys_to_cooling() + usages)
    close_menu(host)
    saved = settled_file(host, SETTINGS_ROUTE, lambda text: text != before)
    return testloop.request(host, SETTINGS_ROUTE) if saved is None else saved


def cooling_text(host):
    """Checks the Control Board's Cooling panel on HOST and returns the clause of the menu check's line that says how it went.

    The panel shows only on a board with a fan connector, which the model /api/status names says
    (testloop.fan_connector()). There the fan's settings are turned one step (turned_fan(), keys_to_fan()) and back
    again, and the settings file has to say each (shown_fan()). On any other board the keys that open Cooling... there
    open the Administration panel (keys_to_cooling()), and the key that would turn the mode (mode_key()) has to leave
    the file's fan settings as they were. Each turn opens and closes the menu (turn_fan()). Settings the panel takes at
    once also go to the kernel then, so the second turn sets back what it uses, and the Pi's own settings file is then
    put back over HTTP, also where a step failed. Raises CheckFailed where the file does not say what the keys set, or
    where the mode changed on a board without a fan connector; a step that fails closes the menu (menu_closed())."""
    model = testloop.status(host).get("model", "")
    original = testloop.request(host, SETTINGS_ROUTE)
    before = shown_fan(original)
    target = turned_fan(before)
    try:
        if not testloop.fan_connector(model):
            after = shown_fan(turn_fan(host, [mode_key(target.mode)]))
            if after != before:
                raise CheckFailed("the Control Board on a %s, which has no fan connector, turned %s to %s"
                                  % (model, fan_text(before), fan_text(after)))
            return "no Cooling... on a %s" % model
        turned = shown_fan(turn_fan(host, keys_to_fan(before, target)))
        if turned != target:
            raise CheckFailed("Cooling... on a %s set %s rather than %s" % (model, fan_text(turned), fan_text(target)))
        back = shown_fan(turn_fan(host, keys_to_fan(target, before)))
        if back != before:
            raise CheckFailed("Cooling... on a %s set %s rather than %s back" % (model, fan_text(back), fan_text(before)))
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s" % (failure, menu_closed(host))) from failure
    finally:
        note("the settings file of %s goes back" % host)
        testloop.request(host, SETTINGS_ROUTE, original, "POST", repeatable=True)
    return "Cooling... on a %s set %s and %s again" % (model, fan_text(target), fan_text(before))


def check_menu(host):
    """The cores' load with the Control Board open and after it closed, then its Cooling panel (cooling_text()). F12 is
    pressed once to open the menu and once to close it (close_menu()), and each time the check waits until the state
    events say so (wait_for_menu()). The NeXT has to run with no dialog of Previous's and no menu showing before
    (require_nextstep_without_menu())."""
    require_nextstep_without_menu(host)
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, True)
    opened = read_cores(host)
    close_menu(host)
    closed = read_cores(host)
    return "open: cores %s; closed: cores %s; %s" % (loads_text(opened), loads_text(closed), cooling_text(host))


def info_lamp_parts(path=F12_LAYOUT):
    """The Info panel's frame and its rows of lamps and load chart in the measured layout at PATH, F12_LAYOUT by default,
    as (frame, rows, chart): the frame a box [left, top, width, height], rows the lamps' boxes of CORE_ROW_KEYS in their
    order, and chart the load chart's lamps' boxes, column by column from the left, each from the bottom. Raises
    CheckFailed where the layout lacks one of them."""
    with open(path, encoding="utf-8") as measured:
        info = json.load(measured)["panels"]["Info"]
    parts = {(part["kind"], part.get("key", "")): part for part in info["parts"]}
    missing = [key for key in CORE_ROW_KEYS if (LEDS_KIND, key) not in parts]
    if missing or (CHART_KIND, LOAD_CHART_KEY) not in parts:
        raise CheckFailed("the Info panel's layout has no lamps for %s" % ", ".join(missing + [LOAD_CHART_KEY]))
    rows = [parts[(LEDS_KIND, key)]["lamps"] for key in CORE_ROW_KEYS]
    return info["frame"], rows, parts[(CHART_KIND, LOAD_CHART_KEY)]["lamps"]


def chart_lamps(root=testloop.ROOT):
    """How many lamps a column of the kit's chart has, as KIT_SCRIPT under ROOT declares it (kit_meters.numbers())."""
    with open(os.path.join(root, KIT_SCRIPT), encoding="utf-8") as script:
        _, value = kit_meters.numbers(script.read(), [CHART_LAMPS_NAME])[CHART_LAMPS_NAME]
    return int(value)


def lamp_lit(ppm, box, offset):
    """Whether the lamp of BOX, [left, top, width, height] in the layout, is lit in the screenshot PPM, the menu's
    picture, its panel moved by OFFSET, (across, down), from where the layout has it: whether a channel of the pixel in
    the middle of the box, put on whole pixels as the kernel draws it (Snapped() in interface/f12/menu_layout.cpp),
    holds LIT_CHANNEL_MIN or more."""
    width, _, pixels = screens.picture(ppm)
    left, top, box_width, box_height = box
    column = offset[0] + (round(left) + round(left + box_width)) // 2
    row = offset[1] + (round(top) + round(top + box_height)) // 2
    start = (row * width + column) * PIXEL_BYTES
    return max(pixels[start:start + PIXEL_BYTES]) >= LIT_CHANNEL_MIN


def info_offset(ppm, frame):
    """How far the Info panel in the screenshot PPM stands from FRAME, its place in the layout, as (across, down): its
    frame's top left pixel (panel_frame()) less FRAME's. Raises CheckFailed where no panel shows."""
    found = panel_frame(ppm)
    if found is None:
        raise CheckFailed("the Info panel does not show")
    return found[0] - round(frame[0]), found[1] - round(frame[1])


def lit_rows(ppm, rows, offset):
    """How many lamps of each of ROWS, the lamps' boxes of each core's row, are lit in the screenshot PPM (lamp_lit())."""
    return [sum(lamp_lit(ppm, box, offset) for box in row) for row in rows]


def lit_columns(ppm, chart, lamps, offset):
    """How many lamps of each column of CHART, the chart's lamps' boxes, LAMPS a column, are lit in the screenshot PPM
    (lamp_lit()), from the left."""
    return [sum(lamp_lit(ppm, box, offset) for box in chart[start:start + lamps]) for start in range(0, len(chart), lamps)]


def check_info_lamps(host):
    """The Control Board's Info panel shows each core's share as a row of lamps and the load as a chart of them, updating
    while it is open.

    The NeXT has to run with no dialog of Previous's and no menu showing (require_nextstep_without_menu()). The menu is
    opened alone (open_menu_alone()) and Info opened with its keys (testloop.keys_to_open()); the cores' load is read
    from the activity stream (read_cores()), then two pictures are taken INFO_PICTURES_APART_SECONDS apart, and F12
    closes the menu (close_menu()). The lamps stand where the measured layout has them (info_lamp_parts()), moved with
    the panel (info_offset()). Each core's row has to light the stream's share of its lamps within CORE_LAMPS_SLACK, the
    chart's newest column has to be lit, and the panel has to differ between the two pictures. Raises CheckFailed where
    one does not hold; a step that fails closes the menu (menu_closed())."""
    frame, rows, chart = info_lamp_parts()
    lamps = chart_lamps()
    require_nextstep_without_menu(host)
    fan_connector = testloop.fan_connector(testloop.status(host).get("model", ""))
    try:
        open_menu_alone(host)
        press_keys(host, testloop.keys_to_open(testloop.ENTRY_INFO, fan_connector))
        loads = read_cores(host)
        first = testloop.screenshot(host)
        time.sleep(INFO_PICTURES_APART_SECONDS)
        second = testloop.screenshot(host)
        close_menu(host)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s" % (failure, menu_closed(host))) from failure
    offset = info_offset(first, frame)
    lit = lit_rows(first, rows, offset)
    wanted = [round(load / PERCENT * len(row)) for load, row in zip(loads, rows)]
    columns = lit_columns(second, chart, lamps, info_offset(second, frame))
    text = "cores lit %s of %d, the stream's %s; load columns %s" % (
        " ".join(str(count) for count in lit), len(rows[0]), loads_text(loads), " ".join(str(count) for count in columns))
    off = [core for core, (count, share) in enumerate(zip(lit, wanted)) if abs(count - share) > CORE_LAMPS_SLACK]
    if off:
        raise CheckFailed("%s: core %s off the stream's share" % (text, ", ".join(str(core) for core in off)))
    if not columns or columns[-1] == 0:
        raise CheckFailed("%s: the chart's newest column is dark" % text)
    if first == second:
        raise CheckFailed("%s: the Info panel did not change in %d s" % (text, INFO_PICTURES_APART_SECONDS))
    return text


def check_tone(host):
    """The Control Board's pointer follows the mouse while each of TONES plays: the Sound panel's Play NeXT Tone and Play
    Test Tone, each pressed with Space while the pointer moves at once (play_tone()). The line names, for each, the
    output the sound plays on, the pixels that changed and their box, and the seconds from Space to the picture: `Play
    NeXT Tone on HDMI1: 192 pixels changed within (399, 299, 529, 314), the picture 0.8 s after Space; Play Test Tone
    ...`.

    The tone's length is read first (tone_seconds()). The NeXT has to run in NeXTSTEP with no dialog of Previous's and
    no menu showing (require_nextstep_without_menu()). The menu is then opened alone (open_menu_alone()), the pointer
    taken into the top left corner of its picture by HOME_DISTANCE, and the keys to each tone's button pressed
    (keys_to_tone()). F12 closes the menu at the end (close_menu()), and also where a step from the first F12 on fails,
    which the failure then says (menu_closed()). The pictures are kept where the check fails, and the failure of a tone
    names their folder (require_tone_held())."""
    length = tone_seconds()
    require_nextstep_without_menu(host)
    try:
        open_menu_with_pointer_home(host)
        folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % TONE_STEP)
        parts = []
        focus = None
        for tone in TONES:
            press_keys(host, keys_to_tone(tone.tabs, focus))
            focus = tone.tabs
            parts.append(play_tone(host, folder, tone, length))
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s" % (failure, menu_closed(host))) from failure
    close_menu(host)
    shutil.rmtree(folder)
    return "; ".join(parts)


def check_admin_password(host):
    """The Control Board's Administration panel sets the admin password, and refuses two entries that differ.

    The Pi's own password (testloop.admin_password()) signs in first, and its session is kept. Three passwords are
    drawn in memory (temporary_passwords()), and none of them is printed or written anywhere. The NeXT has to run in
    NeXTSTEP with no dialog of Previous's and no menu showing (require_nextstep_without_menu()). Each time the menu is
    opened alone with its pointer in its corner (open_menu_with_pointer_home()), and the keys go to New Password
    (keys_to_new_password()) and then set the password (keys_to_set_password()).

    First two passwords that differ are typed into the two entries: the note has to say "Passwords do not match."
    (wait_for_note(), MISMATCH_NOTE), and the session and the password have to stay
    (require_password_unchanged()). The menu is closed (close_menu()), which empties the entries, and opened again.
    Then the third password is typed into both: the note has to say "Password changed." (CHANGED_NOTE), the session
    from before has to have ended, the Pi's own password has to be refused, and the new one has to sign in
    (require_password_changed()). The requests in between sign in with the new password (testloop.PASSWORDS). F12
    closes the menu, and the Pi's own password is set back over HTTP and has to sign in (restore_admin_password()).

    Where a step from the first F12 on fails, the menu is closed (menu_closed()) and the Pi's own password set back
    (admin_password_restored()) before the failure is raised, which says how both went and names the screen kept where
    a note did not show (wait_for_note()). An error of any other kind is raised as it is once both are done."""
    original = testloop.admin_password()
    first, second, temporary = temporary_passwords(TEMPORARY_PASSWORDS, original)
    require_nextstep_without_menu(host)
    kept = testloop.session(host)
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % ADMIN_PASSWORD_STEP)
    try:
        open_menu_with_pointer_home(host)
        press_keys(host, keys_to_new_password() + keys_to_set_password(first, second))
        wait_for_note(host, MISMATCH_NOTE, folder)
        require_password_unchanged(host, original, kept)
        close_menu(host)
        open_menu_with_pointer_home(host)
        testloop.PASSWORDS[host] = temporary
        press_keys(host, keys_to_new_password() + keys_to_set_password(temporary, temporary))
        wait_for_note(host, CHANGED_NOTE, folder)
        require_password_changed(host, original, temporary, kept)
        close_menu(host)
        restored = restore_admin_password(host, original, temporary)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s; %s" % (failure, menu_closed(host), admin_password_restored(host, original, temporary))) \
            from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with its menu closed and its own password.
        menu_closed(host)
        admin_password_restored(host, original, temporary)
        raise
    shutil.rmtree(folder)
    return ("two entries that differ showed \"Passwords do not match.\" and kept the password and its session; a new "
            "password showed \"Password changed.\", ended the session from before, refused the original password and "
            "signed in; %s" % restored)


def file_values(text):
    """The values in TEXT, the bytes of the settings file (SETTINGS_ROUTE) or of previous.cfg (EMULATOR_CONFIG_ROUTE),
    by (section, key): each line that holds SETTING_SEPARATOR, `KEY=VALUE` or `KEY = VALUE`, gives its key and its value
    without the spaces around them, under the section of the last line `[SECTION]` before it (SECTION_OPEN,
    SECTION_CLOSE), or None before any, as in the settings file, which has none. A key a section holds twice keeps its
    last value."""
    separator = SETTING_SEPARATOR.decode("ascii")
    values = {}
    section = None
    for line in text.decode("utf-8", "replace").splitlines():
        stripped = line.strip()
        if stripped.startswith(SECTION_OPEN) and stripped.endswith(SECTION_CLOSE):
            section = stripped[len(SECTION_OPEN):-len(SECTION_CLOSE)]
        elif separator in stripped:
            key, _, value = stripped.partition(separator)
            values[(section, key.strip())] = value.strip()
    return values


def value_name(section, key):
    """KEY of SECTION (file_values()) as a check's line names it: `[Floppy] bWriteProtected0`, or `volume` without a
    section."""
    return key if section is None else "%s%s%s %s" % (SECTION_OPEN, section, SECTION_CLOSE, key)


def differing(first, second, leaving):
    """The names (value_name()) of the keys, in order, whose values differ between FIRST and SECOND, two results of
    file_values(), a key that only one of them holds included, and LEAVING, a (section, key), left out."""
    keys = (set(first) | set(second)) - {leaving}
    return sorted(value_name(*key) for key in keys if first.get(key) != second.get(key))


def settled_file(host, route, saved):
    """The bytes of HOST's file at ROUTE once SAVED, a function of those bytes, says the menu's save reached them. The
    file is first read after SAVE_SETTLE_SECONDS and then every SAVE_POLL_SECONDS, as the menu saves it after the
    state says it closed (RunMenu() and Finish() in interface/f12/front/menu_front.cpp), and a reading counts only
    where SAVED holds for it and the reading before it was the same, as a reading while the file is written gives part
    of it. Returns None where no reading counts within SAVE_WAIT_SECONDS of the first."""
    time.sleep(SAVE_SETTLE_SECONDS)
    deadline = time.monotonic() + SAVE_WAIT_SECONDS
    previous = None
    while True:
        text = testloop.request(host, route)
        if text == previous and saved(text):
            return text
        if time.monotonic() >= deadline:
            return None
        previous = text
        time.sleep(SAVE_POLL_SECONDS)


def saved_values(host, value, before):
    """The values of the file VALUE's menu saves on HOST (MenuValue.route, file_values()) once its key holds something
    other than in BEFORE, the file's values before the menu opened (settled_file()). Returns None where the key does
    not change within SAVE_WAIT_SECONDS."""
    target = (value.section, value.key)

    def changed(text):
        """True where TEXT, the file's bytes, holds the key with a value other than in BEFORE."""
        values = file_values(text)
        return target in values and values[target] != before.get(target)

    text = settled_file(host, value.route, changed)
    return None if text is None else file_values(text)


def turn_value(host, value, arrow):
    """Opens the Control Board on HOST alone (open_menu_alone()), opens VALUE's panel with the focus on its first control
    (testloop.keys_to_open()), presses VALUE's keys and then ARROW and VALUE's keys after it where ARROW is not None,
    and closes the menu with F12 (close_menu()), which saves what changed."""
    open_menu_alone(host)
    stepped = [] if arrow is None else [arrow] + list(value.after_arrow)
    press_keys(host, testloop.keys_to_open(value.entry) + list(value.keys) + stepped)
    close_menu(host)


def change_value(host, value, before):
    """Changes VALUE, a MenuValue, on HOST with the keyboard alone (turn_value()), from BEFORE, the values of its file
    (file_values()). A switch is turned by its keys. A slider or a pop-up list is stepped by each of STEP_KEYS in turn until
    one changes it, as a step past its end changes nothing. Returns the arrow that changed it, None for a switch, and
    the file's values after (saved_values()). Raises CheckFailed where nothing changed it."""
    for arrow in STEP_KEYS if value.arrows else (None,):
        turn_value(host, value, arrow)
        after = saved_values(host, value, before)
        if after is not None:
            return arrow, after
    raise CheckFailed("the %s panel's keys left %s at %s" % (value.panel, value_name(value.section, value.key),
                                                             before.get((value.section, value.key))))


def check_value(host, value):
    """VALUE, a MenuValue, changed with the keyboard alone (change_value()) and turned back the same way: a switch by
    the same keys, a slider or a pop-up list by the other arrow (BACK_KEYS). Returns the part of the menu-keys line that
    says so, `Sound: volume 100 to 90 and back`, or `Startup: boot_screen_seconds unset to 3 and back to 5` for a key
    the file did not hold before, followed by the other keys the first save wrote, which the way back
    kept, such as `, the save also wrote [Dimension] bI860Thread`, as Previous writes the i860's thread from the Pi's
    cores whatever the file said (Configuration_Apply() in third_party/previous/src/configuration.c).

    Raises CheckFailed where the way back does not change the key, where it gives the key a value other than before,
    and where it changes any other key, which is a control the keys reached that they should not have. A key the file
    did not hold before only has to change on the way back."""
    target = (value.section, value.key)
    name = value_name(*target)
    before = file_values(testloop.request(host, value.route))
    arrow, changed = change_value(host, value, before)
    turn_value(host, value, BACK_KEYS.get(arrow))
    restored = saved_values(host, value, changed)
    if restored is None:
        raise CheckFailed("the %s panel's keys turned %s to %s, and the way back left it there"
                          % (value.panel, name, changed.get(target)))
    if target in before and restored.get(target) != before[target]:
        raise CheckFailed("the %s panel's keys turned %s from %s to %s, and the way back to %s"
                          % (value.panel, name, before[target], changed.get(target), restored.get(target)))
    others = differing(changed, restored, target)
    if others:
        raise CheckFailed("the way back in the %s panel also changed %s" % (value.panel, ", ".join(others)))
    if target in before:
        text = "%s: %s %s to %s and back" % (value.panel, name, before[target], changed.get(target))
    else:
        text = "%s: %s unset to %s and back to %s" % (value.panel, name, changed.get(target), restored.get(target))
    written = differing(before, changed, target)
    return text + (", the save also wrote %s" % ", ".join(written) if written else "")


def steady_picture(host):
    """HOST's screenshot once two taken one after the other are the same (testloop.screenshot()), so that the Control Board
    has drawn what its keys changed. Raises CheckFailed where none are within PICTURE_WAIT_SECONDS."""
    deadline = time.monotonic() + PICTURE_WAIT_SECONDS
    picture = testloop.screenshot(host)
    while time.monotonic() < deadline:
        again = testloop.screenshot(host)
        if again == picture:
            return picture
        picture = again
    raise CheckFailed("the Control Board's picture kept changing for %d s" % PICTURE_WAIT_SECONDS)


def changed_picture(host, before, what):
    """Waits until HOST's screenshot (testloop.screenshot()) differs from BEFORE. Raises CheckFailed, which says that
    WHAT did not show, where it still does not after PICTURE_WAIT_SECONDS."""
    deadline = time.monotonic() + PICTURE_WAIT_SECONDS
    while time.monotonic() < deadline:
        if testloop.screenshot(host) != before:
            return
    raise CheckFailed("%s did not show within %d s" % (what, PICTURE_WAIT_SECONDS))


def check_entry_shows(host, entry, fan_connector):
    """The Control Board's entry ENTRY (testloop.ENTRY_INFO or one of QUESTION_ENTRIES) on HOST shows its panel or its
    question at Return and is left with Escape. The menu is opened alone (open_menu_alone()), the entry lit
    (testloop.downs_to(), with FAN_CONNECTOR, whether HOST's menu shows Cooling...), and the picture taken once it is
    steady (steady_picture()). Return has to change it (changed_picture()). Escape goes back from the panel to the menu
    and answers a question Cancel (MenuInput::PanelKey() and MenuInput::QuestionKey() in
    interface/f12/menu_input.cpp), after which the steady picture has to be the one with the entry lit again. F12 closes the menu (close_menu()). Raises CheckFailed where a picture
    does not change or does not come back."""
    open_menu_alone(host)
    press_keys(host, [testloop.USAGE_DOWN] * testloop.downs_to(entry, fan_connector))
    lit = steady_picture(host)
    testloop.key(host, testloop.USAGE_RETURN)
    changed_picture(host, lit, "entry %d's panel or question" % entry)
    testloop.key(host, testloop.USAGE_ESCAPE)
    if steady_picture(host) != lit:
        raise CheckFailed("Escape from entry %d's panel or question did not bring the menu back with it lit" % entry)
    close_menu(host)


def check_switch_shows(host, value):
    """VALUE, a MenuValue of a switch whose file does not keep it on HOST (MenuValue.kept_with), turned on and off with
    the keyboard alone in the Control Board's picture: the menu is opened alone (open_menu_alone()), VALUE's panel opened
    (testloop.keys_to_open()), and VALUE's keys pressed up to the last, Space, which turns the switch. Space has to
    change the steady picture (steady_picture(), changed_picture()), and Space again has to bring it back. F12 closes
    the menu (close_menu()). Returns the part of the menu-keys line that says so, and raises CheckFailed where a picture
    does not change or does not come back."""
    open_menu_alone(host)
    press_keys(host, testloop.keys_to_open(value.entry) + list(value.keys[:-1]))
    before = steady_picture(host)
    testloop.key(host, value.keys[-1])
    changed_picture(host, before, "the %s panel's switch %s" % (value.panel, value_name(value.section, value.key)))
    testloop.key(host, value.keys[-1])
    if steady_picture(host) != before:
        raise CheckFailed("the %s panel's switch %s did not turn back in the picture"
                          % (value.panel, value_name(value.section, value.key)))
    close_menu(host)
    return "%s: %s turned on and off in the picture, as %s is not %s" % (
        value.panel, value_name(value.section, value.key), value_name(*value.kept_with), CONFIG_TRUE)


def check_menu_value(host, value, config):
    """VALUE, a MenuValue, changed and turned back with the keyboard alone on HOST: read back from its file
    (check_value()) where CONFIG, the values of previous.cfg before (file_values()), keeps it, and in the picture
    (check_switch_shows()) where its MenuValue.kept_with is not CONFIG_TRUE there. Returns that part of the menu-keys
    line."""
    if value.kept_with is not None and config.get(value.kept_with) != CONFIG_TRUE:
        return check_switch_shows(host, value)
    return check_value(host, value)


def hide_menu(host, fan_connector):
    """The Control Board's entry Hide on HOST closes the menu at Return: the menu is opened alone (open_menu_alone()), Hide
    opened (testloop.keys_to_open(), testloop.ENTRY_HIDE, with FAN_CONNECTOR, whether HOST's menu shows Cooling...),
    and the state events have to say the menu no longer shows (wait_for_menu())."""
    open_menu_alone(host)
    press_keys(host, testloop.keys_to_open(testloop.ENTRY_HIDE, fan_connector))
    wait_for_menu(host, False)


def close_button_middle(frame):
    """The middle of the close button of the Control Board's panel whose frame is FRAME, (left, top, right, bottom), as
    (x, y): in from the frame's right by its line, the title bar's ledge and inset and half the button, and down by the
    line, the ledge and the button centered in the bar above its shadow, as CloseButtonOf() in
    interface/nextstep/window.cpp puts it, from the kit's measures (screens.kit_pixels())."""
    line = screens.kit_pixels("frame-line") + screens.kit_pixels("title-ledge")
    button = screens.kit_pixels("window-button")
    bar_room = screens.kit_pixels("title-bar") - button
    return (frame[2] - line - screens.kit_pixels("title-inset") - button // 2,
            frame[1] + line + bar_room // 2 + button // 2)


def click_at(host, target, folder, slack=POINTER_SLACK):
    """Clicks HOST's Control Board at TARGET, (x, y) in its picture. The pointer is taken into the picture's top left corner
    and, once the picture is steady (steady_picture()), toward TARGET by at most MEASURING_PIXELS across and down
    (pointer_to()), which measures how far it moves for the mouse's units. It is taken into the corner again and from
    there to TARGET with that measure (pointer_to(), within SLACK), and the left button is clicked (click()). Returns
    the pointer's tip. The pictures are files in FOLDER."""
    measuring = tuple(min(edge, MEASURING_PIXELS) for edge in target)
    move(host, -HOME_DISTANCE, -HOME_DISTANCE, step=HOME_STEP)
    _, _, scale = pointer_to(host, steady_picture(host), measuring, folder)
    move(host, -HOME_DISTANCE, -HOME_DISTANCE, step=HOME_STEP)
    _, tip, _ = pointer_to(host, steady_picture(host), target, folder, slack, scale)
    click(host)
    return tip


def pointer_boxes(tips, origin=(0, 0)):
    """The boxes the pointer may cover with its tip at each of TIPS (pointer_box()), moved as a picture cut out at
    ORIGIN, (left, top), puts them."""
    return [tuple(edge - origin[index % 2] for index, edge in enumerate(pointer_box(tip))) for tip in tips]


def require_same(first, second, box, tips, folder, what):
    """Raises CheckFailed, which says WHAT, where the pictures FIRST and SECOND differ inside BOX, (left, top, right,
    bottom), the pointer's boxes at TIPS left out (differences(), pointer_boxes()). The pictures are files in FOLDER."""
    count, found = differences(crop(first, box), crop(second, box), folder, pointer_boxes(tips, box[:2]))
    if count:
        raise CheckFailed("%s: %d pixels differ within %s of %s; pictures in %s"
                          % (what, count, found, box, folder))


def changed_steady_picture(host, before, what):
    """HOST's steady picture (steady_picture()) once it differs from BEFORE (changed_picture(), which says WHAT did not
    show)."""
    changed_picture(host, before, what)
    return steady_picture(host)


def uncovered_middle(back, front):
    """The middle of the largest part of the panel whose frame is BACK that the panel whose frame is FRONT leaves
    uncovered, below BACK's title bar (title_bar_bottom()), as (x, y): the strips of BACK above, below, left and right
    of FRONT. None where no strip is wider and taller than CLICK_SLACK reaches on both sides of its middle."""
    left, _, right, bottom = back
    top = title_bar_bottom(back)
    strips = ((left, top, right, min(front[1], bottom)), (left, max(front[3], top), right, bottom),
              (left, top, min(front[0], right), bottom), (max(front[2], left), top, right, bottom))
    reach_x, reach_y = (2 * slack + 1 for slack in CLICK_SLACK)
    fitting = [strip for strip in strips if strip[2] - strip[0] >= reach_x and strip[3] - strip[1] >= reach_y]
    if not fitting:
        return None
    largest = max(fitting, key=lambda strip: (strip[2] - strip[0]) * (strip[3] - strip[1]))
    return (largest[0] + largest[2]) // 2, (largest[1] + largest[3]) // 2


def title_bar_bottom(frame):
    """The row below the title bar, its shadow included, of the Control Board's panel whose frame is FRAME, (left, top,
    right, bottom), as TitleBarOf() in interface/nextstep/window.cpp puts it, from the kit's measures
    (screens.kit_pixels())."""
    return (frame[1] + screens.kit_pixels("frame-line") + screens.kit_pixels("title-ledge")
            + screens.kit_pixels("title-bar") + screens.kit_pixels("title-shadow"))


def require_same_in(first, second, boxes, tips, folder, what):
    """require_same() inside each of BOXES."""
    for box in boxes:
        require_same(first, second, box, tips, folder, what)


def check_key_window(host):
    """Two of the Control Board's panels on HOST open at once, the key window in front, with the keyboard and the mouse,
    wherever the panels stand.

    The menu is opened alone with its pointer home (open_menu_with_pointer_home()) and Startup opened with the keys
    (testloop.keys_to_open()): the picture ALONE. A click on Machine... opens the Machine panel in front of it, and
    Escape closes the Machine panel and leaves Startup the key window, its entry lit: ALONE again. Escape closes
    Startup, Up lights Machine... and Return opens the Machine panel alone: MACHINE, whose panel and menu have to be
    what the click showed. A click on Startup... brings Startup to the front over it: Startup and the menu have to be as
    in ALONE. A click into the part of the Machine panel Startup leaves uncovered (uncovered_middle()) brings the
    Machine panel to the front and does nothing else, as NeXTSTEP's first click into a window that is not the key
    window: its panel and the menu as in MACHINE. A click on its close button closes it and leaves Startup the key
    window: ALONE again. F10 takes the keys from Startup to the menu, which changes the picture, and F10 again gives
    them back: ALONE again. F10, Up and Return then open the Machine panel over Startup with the keyboard alone, which
    has to be the picture the click on Machine... showed, and Escape closes it: ALONE again. Escapes close the menu
    (escape_until_closed()). Only the panel in front and the menu are
    compared where the other panel may show beside it, and each comparison leaves the pointer's boxes out
    (require_same()). Returns the part of the menu-keys line that says so. Raises CheckFailed where a panel is not
    found, where Startup leaves too little of the Machine panel uncovered to click into, and where a picture does not
    change, differs or does not come back. The pictures are files in a folder of their own, which stays only where a
    step failed."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "key-window")
    home = (0, 0)
    menu_box = screens.menu_region()
    open_menu_with_pointer_home(host)
    menu = steady_picture(host)
    press_keys(host, testloop.keys_to_open(testloop.ENTRY_STARTUP))
    alone = changed_steady_picture(host, menu, "the Startup panel")
    width, height, _ = screens.picture(alone)
    whole = (0, 0, width, height)
    startup = panel_frame(alone)
    machine_entry = click_at(host, screens.menu_entry_middle(testloop.ENTRY_MACHINE), folder)
    over = changed_steady_picture(host, alone, "the Machine panel over Startup")
    testloop.key(host, testloop.USAGE_ESCAPE)
    require_same(alone, changed_steady_picture(host, over, "Startup after Escape"), whole, [home, machine_entry], folder,
                 "Escape did not close the Machine panel and leave Startup the key window with its entry lit")
    testloop.key(host, testloop.USAGE_ESCAPE)
    press_keys(host, [testloop.USAGE_UP, testloop.USAGE_RETURN])
    machine = changed_steady_picture(host, alone, "the Machine panel alone")
    frame = panel_frame(machine)
    into_target = None if startup is None or frame is None else uncovered_middle(frame, startup)
    if into_target is None:
        raise CheckFailed("the Startup panel at %s leaves too little of the Machine panel at %s uncovered to click into"
                          % (startup, frame))
    require_same_in(over, machine, [frame, menu_box], [machine_entry], folder,
                    "the Machine panel a click on its entry opened over Startup is not the one Return opens alone")
    startup_entry = click_at(host, screens.menu_entry_middle(testloop.ENTRY_STARTUP), folder)
    behind = changed_steady_picture(host, machine, "Startup over the Machine panel")
    require_same_in(alone, behind, [startup, menu_box], [home, machine_entry, startup_entry], folder,
                    "Startup brought to the front over the Machine panel is not as it is alone")
    into = click_at(host, into_target, folder, CLICK_SLACK)
    require_same_in(machine, changed_steady_picture(host, behind, "the Machine panel brought to the front"),
                    [frame, menu_box], [machine_entry, startup_entry, into], folder,
                    "a first click into the Machine panel behind Startup did more than bring it to the front")
    closed = click_at(host, close_button_middle(frame), folder, CLICK_SLACK)
    require_same(alone, changed_steady_picture(host, machine, "Startup after the close button"), whole, [home, closed],
                 folder, "the Machine panel's close button did not close it and leave Startup the key window")
    testloop.key(host, testloop.USAGE_F10)
    in_menu = changed_steady_picture(host, alone, "Startup with the keys in the menu after F10")
    testloop.key(host, testloop.USAGE_F10)
    require_same(alone, changed_steady_picture(host, in_menu, "Startup after F10 from the menu"), whole, [home, closed],
                 folder, "F10 from the menu did not give the keys back to Startup")
    press_keys(host, [testloop.USAGE_F10, testloop.USAGE_UP, testloop.USAGE_RETURN])
    keyed = changed_steady_picture(host, alone, "the Machine panel over Startup after F10, Up and Return")
    require_same(over, keyed, whole, [machine_entry, closed], folder,
                 "the Machine panel F10, Up and Return opened over Startup is not the one a click on its entry opened")
    testloop.key(host, testloop.USAGE_ESCAPE)
    require_same(alone, changed_steady_picture(host, keyed, "Startup after Escape from the Machine panel"), whole,
                 [home, closed], folder, "Escape did not close the Machine panel F10 opened and leave Startup the key window")
    escape_until_closed(host)
    shutil.rmtree(folder)
    return ("Startup and Machine open at once: a click on an entry and into the panel behind brought it to the front, "
            "its first click doing nothing else, Escape and the close button closed the key window and left the other "
            "the key window with its entry lit, F10 took the keys to the menu and back, and F10, Up and Return opened "
            "the Machine panel over Startup with the keyboard alone")


def require_no_restart(host, boot, starts):
    """Raises CheckFailed where HOST started again since its status named BOOT (testloop.status()), where its NeXT
    started again since the structured state counted STARTS (testloop.STARTS_MEMBER), or where the NeXT does not run, as
    after a question of the menu-keys check that was answered yes."""
    if testloop.status(host).get("boot") != boot:
        raise CheckFailed("the Pi started again")
    state = testloop.system_state(host)
    now = state.get(testloop.PREVIOUS_MEMBER, {}).get(testloop.STARTS_MEMBER)
    if now != starts or not testloop.next_running(state):
        raise CheckFailed("the NeXT started %s times rather than %s, running %s"
                          % (now, starts, testloop.next_running(state)))


def file_put_back(host, route, original, name):
    """Writes ORIGINAL, the bytes of HOST's file at ROUTE from before a check, back where the file differs, and reads it
    back. Returns a clause that names the file NAME and says how that went, and whether the file is as it was."""
    try:
        if testloop.request(host, route) == original:
            return "%s is as it was" % name, True
        testloop.request(host, route, original, "POST", repeatable=True)
        written_back = testloop.request(host, route) == original
    except testloop.TestLoopError as failure:
        return "%s could not be compared or written back: %s" % (name, failure), False
    return "%s was written back%s" % (name, "" if written_back else " and still differs"), written_back


def menu_files_put_back(host, originals):
    """Puts HOST's settings file and previous.cfg back as ORIGINALS, their bytes by route, holds them (file_put_back()),
    and says how that went, as one clause. The kernel keeps the values in memory, which the way back gave their values
    from before, so the files need no restart."""
    names = {SETTINGS_ROUTE: SETTINGS_NAME, EMULATOR_CONFIG_ROUTE: EMULATOR_CONFIG_NAME}
    return ", ".join(file_put_back(host, route, original, names[route])[0] for route, original in originals.items())


def check_menu_keys(host):
    """Every entry of the Control Board reached with the keyboard alone, as interface/f12/menu_input.hpp promises.

    The NeXT has to run in NeXTSTEP with no dialog of Previous's and no menu showing (require_nextstep_without_menu()),
    and the settings file and previous.cfg are kept. Each of MENU_VALUES is changed and turned back with keys, and read
    back from its file or seen in the picture where the file does not keep it (check_menu_value()). Info and each of
    QUESTION_ENTRIES show their panel or question at Return and are left with Escape (check_entry_shows()), two panels
    open at once follow the key window (check_key_window()), and Hide closes the menu (hide_menu()). The Pi and the NeXT
    must not have started again since (require_no_restart()). The two files are then put back where the saves wrote them
    otherwise (menu_files_put_back()), also where a step failed, which the failure then says together with how the
    menu was closed (menu_closed()). An error of any other kind is raised as it is once both are done."""
    require_nextstep_without_menu(host)
    originals = {route: testloop.request(host, route) for route in (SETTINGS_ROUTE, EMULATOR_CONFIG_ROUTE)}
    status = testloop.status(host)
    boot = status.get("boot")
    fan_connector = testloop.fan_connector(status.get("model", ""))
    starts = testloop.system_state(host).get(testloop.PREVIOUS_MEMBER, {}).get(testloop.STARTS_MEMBER)
    try:
        config = file_values(originals[EMULATOR_CONFIG_ROUTE])
        parts = [check_menu_value(host, value, config) for value in MENU_VALUES]
        for entry in (testloop.ENTRY_INFO,) + QUESTION_ENTRIES:
            check_entry_shows(host, entry, fan_connector)
        parts.append(check_key_window(host))
        hide_menu(host, fan_connector)
        require_no_restart(host, boot, starts)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s; %s" % (failure, menu_closed(host), menu_files_put_back(host, originals))) \
            from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with its menu closed and its files as they were.
        menu_closed(host)
        menu_files_put_back(host, originals)
        raise
    return "%s; Info and the questions of Restart NeXT, Restart Previously and Power Off shown and left with Escape, " \
           "Hide closed the menu; %s" % ("; ".join(parts), menu_files_put_back(host, originals))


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
    moved = settled_screenshot(host, folder, bar[:2])
    new_bar = title_bar(moved)
    if new_bar is None or new_bar[2] != bar[2]:
        raise CheckFailed("the title bar is gone after the drag; pictures in %s" % folder)
    shift = (new_bar[0] - bar[0], new_bar[1] - bar[1])
    new_window = (window[0] + shift[0], window[1] + shift[1], window[2] + shift[0], window[3] + shift[1])
    if new_window[0] < 0 or new_window[1] < 0 or new_window[2] > DOCK_LEFT or new_window[3] > height:
        raise CheckFailed("the window went off the screen to %s; pictures in %s" % (new_window, folder))
    relative_tip = (tip[0] - window[0], tip[1] - window[1])
    count, box = differences(crop(picture, window), crop(moved, new_window), folder, [pointer_box(relative_tip)])
    drag(host, -dx, -dy)
    back = bring_back(host, folder, bar, pixels_per_unit(shift, (dx, dy)), new_bar[:2])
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
    """The File Viewer dragged to and fro for LOAD_SECONDS with a mouse request every LOAD_PACE_SECONDS (Pace): the
    window's size, the moves a second it got, the cores' load meanwhile, and NeXTSTEP's speed and the i860's share
    between a reading of the structured state just before the button goes down and one just after it comes up. The
    speed depends on the window's size and on the moves a second, so the line names both: `window 750x655 dragged for
    60 s at 10.0 moves a second: cores ...`."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "load")
    picture, bar, _ = grab_title_bar(host, folder)
    shutil.rmtree(folder)
    height = window_height(picture, bar[0], bar[1])
    reader = CoreReader(host).start()
    before = testloop.system_state(host)
    started = time.monotonic()
    testloop.mouse(host, 0, 0, LEFT_BUTTON)
    pace = Pace(LOAD_PACE_SECONDS)
    try:
        while time.monotonic() - started < LOAD_SECONDS:
            move(host, LOAD_SWING[0], LOAD_SWING[1], LEFT_BUTTON, pause=pace)
            move(host, -LOAD_SWING[0], -LOAD_SWING[1], LEFT_BUTTON, pause=pace)
        moves = pace.rate()
    finally:
        testloop.mouse(host, 0, 0, NO_BUTTON)
    after = testloop.system_state(host)
    dragged = time.monotonic() - started
    loads = mean_loads(reader.stop())
    return "window %dx%d dragged for %d s at %.1f moves a second: cores %s; %s" % (
        bar[2], height, dragged, moves, loads_text(loads), speed_text(shares_between(before, after)))


def click_on_workspace(host, target, folder):
    """Clicks HOST's left button with the pointer at TARGET, (x, y) on NeXTSTEP's screen: the pointer taken into the
    top left corner (home_on_workspace()), the screen left to settle (settled_screenshot()), as a click before may still
    be drawing and a change of its own would pass for the pointer, and the pointer taken from there to TARGET
    (pointer_to()). The pictures are files in FOLDER."""
    home_on_workspace(host)
    pointer_to(host, settled_screenshot(host, folder), target, folder)
    click(host)


def command_key(host, letter):
    """Presses LETTER's key on HOST with NeXTSTEP's Command held (USAGE_LEFT_GUI), and lets Command go afterwards, also
    where the letter's request fails."""
    testloop.key(host, USAGE_LEFT_GUI, testloop.KEY_PRESSED)
    try:
        testloop.type_text(host, letter)
    finally:
        testloop.key(host, USAGE_LEFT_GUI, testloop.KEY_RELEASED)


def changed_screen(host, before, folder, seconds, what):
    """HOST's settled screen (settled_screenshot()) once its part left of the dock (screen_only()) differs from
    BEFORE, a screenshot. Screenshots are taken one after the other until one differs. Raises CheckFailed, which says
    that WHAT did not show, where none does within SECONDS. The pictures are files in FOLDER."""
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if differences(screen_only(before), screen_only(testloop.screenshot(host)), folder)[0]:
            return settled_screenshot(host, folder)
    raise CheckFailed("%s did not show within %d s; pictures in %s" % (what, seconds, folder))


def open_backspace(host, folder):
    """Opens BackSpace.app on HOST from the Demos folder on the File Viewer's shelf (DEMOS_SHELF_OFFSET), selected by
    its name typed into the viewer (BACKSPACE_NAME), with the Workspace's File > Open (WORKSPACE_FILE_ITEM,
    FILE_OPEN_ITEM), and waits BACKSPACE_START_SECONDS for it to start. File > Open is asked only once the screen shows
    the selection (changed_screen(), SELECTION_WAIT_SECONDS). The File Viewer has to be the topmost window, as its title
    bar is the first title_bar() finds. Raises CheckFailed where there is no File Viewer, where the typed name changes
    nothing, and where the screen stands still after the open, as a running Boink changes it all the time. The pictures
    are files in FOLDER."""
    home_on_workspace(host)
    bar = title_bar(testloop.screenshot(host))
    if bar is None:
        raise CheckFailed("no title bar on the screen: a File Viewer has to be open on the Workspace")
    shelf = (bar[0] + DEMOS_SHELF_OFFSET[0], bar[1] + DEMOS_SHELF_OFFSET[1])
    click_on_workspace(host, shelf, folder)
    click_on_workspace(host, shelf, folder)
    unnamed = settled_screenshot(host, folder)
    testloop.type_text(host, BACKSPACE_NAME)
    changed_screen(host, unnamed, folder, SELECTION_WAIT_SECONDS, "BackSpace.app selected by its typed name")
    click_on_workspace(host, WORKSPACE_FILE_ITEM, folder)
    click_on_workspace(host, FILE_OPEN_ITEM, folder)
    time.sleep(BACKSPACE_START_SECONDS)
    first = testloop.screenshot(host)
    if differences(screen_only(first), screen_only(testloop.screenshot(host)), folder)[0] == 0:
        raise CheckFailed("the screen stands still after BackSpace.app was opened; pictures in %s" % folder)


def file_menu_shown(ppm):
    """Whether the screenshot PPM shows the Workspace's File submenu: its title bar black from end to end of
    FILE_MENU_TITLE_COLUMNS on FILE_MENU_TITLE_ROW."""
    row = screens.region_rows(ppm, (FILE_MENU_TITLE_COLUMNS[0], FILE_MENU_TITLE_ROW, FILE_MENU_TITLE_COLUMNS[1],
                                    FILE_MENU_TITLE_ROW + 1))[0]
    return row == BLACK * (FILE_MENU_TITLE_COLUMNS[1] - FILE_MENU_TITLE_COLUMNS[0])


def close_file_menu(host, folder):
    """Closes the Workspace's File submenu on HOST with a click on its item where the settled screen shows it
    (file_menu_shown()), and leaves the screen as it is where it does not. The pictures are files in FOLDER."""
    home_on_workspace(host)
    if file_menu_shown(settled_screenshot(host, folder)):
        click_on_workspace(host, WORKSPACE_FILE_ITEM, folder)


def check_boink(host):
    """BackSpace's Boink run for BOINK_SECONDS (open_backspace()): the cores' load meanwhile, and NeXTSTEP's speed and
    the i860's share between a reading of the structured state just after it started and one just before it is quit.
    BackSpace is then quit with Command-Q, and the Workspace's File menu, which File > Open left open, is closed where
    it shows (close_file_menu()), also where a step failed: `Boink for 120 s: cores ...`."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "boink")
    open_backspace(host, folder)
    try:
        reader = CoreReader(host).start()
        before = testloop.system_state(host)
        started = time.monotonic()
        time.sleep(BOINK_SECONDS)
        after = testloop.system_state(host)
        ran = time.monotonic() - started
        loads = mean_loads(reader.stop())
    finally:
        command_key(host, QUIT_LETTER)
        time.sleep(BACKSPACE_START_SECONDS)
        close_file_menu(host, folder)
    shutil.rmtree(folder)
    return "Boink for %d s: cores %s; %s" % (ran, loads_text(loads), speed_text(shares_between(before, after)))


def offered_window(info):
    """The window in bytes that the peer of a connection offers, from INFO, the bytes macOS's TCP_CONNECTION_INFO gave
    for the connection (CONNECTION_INFO_START): its `tcpi_snd_wnd` (SEND_WINDOW_FIELD)."""
    return CONNECTION_INFO_START.unpack_from(info)[SEND_WINDOW_FIELD]


def check_window(host):
    """The window the admin on HOST offers a new connection at the address HOST answers at
    (testloop.answering_address()), read from the Mac's side of the connection (offered_window()) once the admin has
    answered WINDOW_PROBE_REQUEST on it, has to hold WINDOW_BYTES_MIN bytes or more. The line gives the window. Raises
    CheckFailed where the admin takes no connection or does not answer, and on a system whose sockets give no
    TCP_CONNECTION_INFO (CONNECTION_INFO_OPTION)."""
    if CONNECTION_INFO_OPTION is None:
        raise CheckFailed("the window check reads TCP_CONNECTION_INFO, which only macOS's sockets give")
    address = testloop.answering_address(host)
    try:
        with socket.create_connection(address, timeout=testloop.CONNECT_PROBE_SECONDS) as connection:
            connection.sendall(WINDOW_PROBE_REQUEST)
            answered = connection.recv(WINDOW_PROBE_ANSWER_BYTES)
            info = connection.getsockopt(socket.IPPROTO_TCP, CONNECTION_INFO_OPTION, CONNECTION_INFO_START.size)
    except OSError as error:
        raise CheckFailed("the admin at %s:%d took no connection: %s" % (address[0], address[1], error)) from error
    if not answered:
        raise CheckFailed("the admin at %s:%d closed the connection without an answer" % address)
    window = offered_window(info)
    text = "the admin offers a window of %d bytes" % window
    if window < WINDOW_BYTES_MIN:
        raise CheckFailed("%s, fewer than the %d bytes an upload needs while NeXTSTEP runs" % (text, WINDOW_BYTES_MIN))
    return text


def ping_replies(text, day):
    """The replies ping printed in TEXT with PING_TIME_OPTION (PING_REPLY_LINE), in the order they arrived, as
    PingReply. A reply's time of day is taken on DAY, the date ping started on, and on the day after for each line
    whose time lies more than PING_MIDNIGHT_SLACK before the line before it, as ping went past midnight. Lines that are
    no reply, such as ping's header, a timeout or its statistics, are left out, and so is a second reply to a sequence
    number already answered."""
    replies, answered, previous = [], set(), None
    for line in text.splitlines():
        found = PING_REPLY_LINE.match(line)
        if found is None or int(found.group(2)) in answered:
            continue
        clock = datetime.datetime.strptime(found.group(1), PING_TIME_FORMAT).time()
        received = datetime.datetime.combine(day, clock)
        if previous is not None and received < previous - PING_MIDNIGHT_SLACK:
            day += datetime.timedelta(days=1)
            received = datetime.datetime.combine(day, clock)
        previous = received
        answered.add(int(found.group(2)))
        replies.append(PingReply(received.timestamp(), int(found.group(2)), float(found.group(3))))
    return replies


def sent_at(reply):
    """When the ping that REPLY answers was sent, in seconds since the epoch: its arrival less its round trip."""
    return reply.received - reply.milliseconds / MILLISECONDS_PER_SECOND


def hold_pings(replies, holds, interval):
    """What REPLIES, a list of PingReply, show over HOLDS, a list of (start, end) in seconds since the epoch, for pings
    sent every INTERVAL seconds, as HoldPings.

    A gap between two replies in a row counts where it spans part of a hold,
    and a hold that no reply comes before or after is bounded by its own
    start or end, so a ping that stalls for the whole hold shows as a gap as
    long as the hold. A round trip counts where its ping was under way during
    a hold. A sequence number that no reply answers between two that are
    answered is a lost ping, sent INTERVAL seconds after the one before it,
    and counts where that falls inside a hold; pings after the last reply are
    not known to be lost, and show as the gap up to the end of the hold."""
    arrivals = sorted(reply.received for reply in replies)
    gaps, trips, lost = [], [], 0
    for start, end in holds:
        bounded = list(arrivals)
        if not bounded or bounded[0] > start:
            bounded.insert(0, start)
        if bounded[-1] < end:
            bounded.append(end)
        gaps += [later - earlier for earlier, later in zip(bounded, bounded[1:]) if later > start and earlier < end]
        trips += [reply.milliseconds for reply in replies if sent_at(reply) <= end and reply.received >= start]
    by_sequence = sorted(replies, key=lambda reply: reply.sequence)
    for earlier, later in zip(by_sequence, by_sequence[1:]):
        for missing in range(1, later.sequence - earlier.sequence):
            sent = sent_at(earlier) + missing * interval
            lost += any(start <= sent <= end for start, end in holds)
    return HoldPings(max(gaps, default=0) * MILLISECONDS_PER_SECOND, max(trips, default=None), lost)


class Pinger:
    """PING_PROGRAM pinging a host every PING_INTERVAL_SECONDS in a process of its own, its output in a file of its
    own, as a context manager: the process starts as the block begins and is terminated and reaped through its own
    handle as the block ends, also where a step in it failed, and the file is removed."""

    def __init__(self, hostname):
        """A pinger of HOSTNAME, a name or an address without a port."""
        self.hostname = hostname
        self.process = None
        self.path = None
        self.day = None

    def __enter__(self):
        """Starts ping, with its output going to a new file of its own."""
        descriptor, self.path = tempfile.mkstemp(prefix=FOLDER_PREFIX_FORMAT % CARD_HOLD_STEP)
        self.day = datetime.date.today()
        with os.fdopen(descriptor, "w") as output:
            self.process = subprocess.Popen([PING_PROGRAM, PING_INTERVAL_OPTION, str(PING_INTERVAL_SECONDS),
                                             PING_NUMERIC_OPTION, PING_TIME_OPTION, self.hostname],
                                            stdout=output, stderr=subprocess.STDOUT)
        return self

    def __exit__(self, kind, error, trace):
        """Terminates ping, kills it where it has not ended within PING_STOP_SECONDS, reaps it, and removes its file."""
        self.process.terminate()
        try:
            self.process.wait(timeout=PING_STOP_SECONDS)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        os.remove(self.path)

    def output(self):
        """What ping has printed so far."""
        with open(self.path, encoding="utf-8", errors="replace") as output:
            return output.read()

    def wait_for(self, condition, missing):
        """The replies ping has printed so far (ping_replies()) once CONDITION holds for them, read every
        PING_POLL_SECONDS. Raises CheckFailed with MISSING, what did not come, where PING_REPLY_WAIT_SECONDS pass first
        or ping ends, with what it printed in the second case."""
        deadline = time.monotonic() + PING_REPLY_WAIT_SECONDS
        while True:
            replies = ping_replies(self.output(), self.day)
            if condition(replies):
                return replies
            if self.process.poll() is not None:
                raise CheckFailed("%s: %s ended with %d: %s" % (missing, PING_PROGRAM, self.process.returncode,
                                                                self.output().strip()))
            if time.monotonic() > deadline:
                raise CheckFailed("%s within %d s" % (missing, PING_REPLY_WAIT_SECONDS))
            time.sleep(PING_POLL_SECONDS)


def taken_hold(host):
    """Has HOST's emulator core hold the card for CARD_HOLD_MS (CARD_HOLD_ROUTE) and reads config.txt at once
    (testloop.firmware_config()), which reads it through FatFs on core 0 and so waits for the hold to end. A read that
    waited less than CARD_HOLD_SHARE_MIN of the hold ran before the emulator's core took it, and a refusal of
    REASON_CARD_HOLD_PENDING means the hold asked for before is not taken yet, after which the check waits
    CARD_HOLD_PENDING_SECONDS; either way the hold is asked for again, CARD_HOLD_TRIES times in all. Returns the hold,
    as (start, end) in seconds since the epoch from just before the request to the end of the read, and the seconds the
    read waited. The end is the start plus the monotonic time since then, so the span never comes out shorter than the
    wait inside it where the wall clock ticks apart from the monotonic one. Raises CheckFailed where no try gave a hold
    that was taken, and passes any other refusal on."""
    path = "%s?%s" % (CARD_HOLD_ROUTE, urllib.parse.urlencode({CARD_HOLD_MS_KEY: CARD_HOLD_MS}))
    least = CARD_HOLD_SHARE_MIN * CARD_HOLD_MS / MILLISECONDS_PER_SECOND
    early, pending = [], 0
    for _ in range(CARD_HOLD_TRIES):
        start, started = time.time(), time.monotonic()
        try:
            testloop.request(host, path, b"", "POST")
        except testloop.Refused as refusal:
            if refusal.reason != REASON_CARD_HOLD_PENDING:
                raise
            pending += 1
            time.sleep(CARD_HOLD_PENDING_SECONDS)
            continue
        read = time.monotonic()
        testloop.firmware_config(host)
        finished = time.monotonic()
        waited = finished - read
        if waited >= least:
            return (start, start + finished - started), waited
        early.append(waited)
    raise CheckFailed("the emulator's core took no hold of %d ms in %d tries: %d reads of config.txt came back after "
                      "%s s, sooner than %.2f s, and %d holds were refused as pending" % (
                          CARD_HOLD_MS, CARD_HOLD_TRIES, len(early), ", ".join("%.2f" % seconds for seconds in early),
                          least, pending))


def check_card_hold(host):
    """HOST pinged from the Mac every PING_INTERVAL_SECONDS (Pinger) while its emulator core holds the card
    CARD_HOLD_ROUNDS times for CARD_HOLD_MS (taken_hold()): over the holds, the longest gap between two replies has to
    stay under REPLY_GAP_MS_MAX and no ping may be lost (hold_pings()). The pings go through PING_PROGRAM, and the
    requests through testloop's. Ping takes the address the admin answers at (testloop.answering_address()), because a
    name that resolves to several addresses leaves ping on the first, which need not answer. The line gives the holds, how long the reads waited, the longest gap, the longest
    round trip and the pings lost: `5 holds of 2000 ms, read waited 2.01 to 2.04 s, longest reply gap 12 ms, longest
    RTT 9 ms, 0 lost`. Raises CheckFailed with that text where the gap or a loss does not hold, and where a hold is not
    taken or ping does not answer."""
    holds, waits = [], []
    with Pinger(testloop.answering_address(host)[0]) as pinger:
        pinger.wait_for(bool, "%s answered no ping" % host)
        for _ in range(CARD_HOLD_ROUNDS):
            hold, waited = taken_hold(host)
            holds.append(hold)
            waits.append(waited)
        last_end = holds[-1][1]
        replies = pinger.wait_for(lambda replies: any(sent_at(reply) > last_end for reply in replies),
                                  "%s answered no ping sent after the last hold" % host)
    pings = hold_pings(replies, holds, PING_INTERVAL_SECONDS)
    trip = "no reply" if pings.rtt_ms is None else "%d ms" % round(pings.rtt_ms)
    text = "%d holds of %d ms, read waited %.2f to %.2f s, longest reply gap %d ms, longest RTT %s, %d lost" % (
        len(holds), CARD_HOLD_MS, min(waits), max(waits), round(pings.gap_ms), trip, pings.lost)
    if pings.gap_ms >= REPLY_GAP_MS_MAX or pings.lost:
        raise CheckFailed("%s; the replies have to come less than %d ms apart with none lost while the emulator's core "
                          "holds the card" % (text, REPLY_GAP_MS_MAX))
    return text


def frame_begin_ticks(recording):
    """The clock's counts at each begin of NEXT_FRAME_MARK_NAME in RECORDING, a profiler_recording.Recording, oldest
    first, from the core that holds the most of them, which is the core that runs the emulator. An empty list where the
    recording names no such mark or holds none."""
    if NEXT_FRAME_MARK_NAME not in recording.marks:
        return []
    frame = recording.marks.index(NEXT_FRAME_MARK_NAME)
    begins = [sorted(record.ticks for record in profiler_recording.records(core)
                     if isinstance(record, profiler_recording.Mark) and record.kind == profiler_recording.Kind.MARK_BEGIN
                     and record.mark == frame)
              for core in recording.cores]
    return max(begins, key=len, default=[])


def frame_gaps(recording):
    """The FrameGaps of RECORDING, a profiler_recording.Recording: the begins of NEXT_FRAME_MARK_NAME (frame_begin_ticks())
    counted, and the gaps between two in a row worked out in milliseconds from the recording's clock."""
    ticks = frame_begin_ticks(recording)
    gaps = sorted(((later - earlier) * MILLISECONDS_PER_SECOND / recording.clock_hz
                   for earlier, later in zip(ticks, ticks[1:])), reverse=True)
    return FrameGaps(len(ticks), gaps[0] if gaps else 0, gaps[1] if len(gaps) > 1 else 0)


def log_hold_failure(gaps):
    """Why GAPS, a FrameGaps, do not pass the log-hold check: the text that says no frame was recorded, or that the
    longest gap reaches FRAME_GAP_MS_MAX. None where they pass."""
    if gaps.frames == 0:
        return "the recording holds no begin of the %s step, so no frame was seen" % NEXT_FRAME_MARK_NAME
    if gaps.longest_ms >= FRAME_GAP_MS_MAX:
        return ("the frames have to come less than %d ms apart while the core that writes the log file waits"
                % FRAME_GAP_MS_MAX)
    return None


def log_hold_text(holds, gaps):
    """The line of the log-hold check for HOLDS holds and GAPS, a FrameGaps: `3 holds of 2000 ms, 1432 frames, longest
    gap between two frames 34 ms, second longest 33 ms`."""
    return "%d holds of %d ms, %d frames, longest gap between two frames %d ms, second longest %d ms" % (
        holds, LOG_HOLD_MS, gaps.frames, round(gaps.longest_ms), round(gaps.second_ms))


def log_hold_asked(host, ms, never_taken):
    """Asks HOST for a hold of the log's writer of MS milliseconds (LOG_HOLD_ROUTE). Raises CheckFailed with NEVER_TAKEN,
    the text that says which hold was not taken, where the route refuses with REASON_LOG_HOLD_PENDING, and passes any
    other refusal on."""
    path = "%s?%s" % (LOG_HOLD_ROUTE, urllib.parse.urlencode({LOG_HOLD_MS_KEY: ms}))
    try:
        testloop.request(host, path, b"", "POST")
    except testloop.Refused as refusal:
        if refusal.reason != REASON_LOG_HOLD_PENDING:
            raise
        raise CheckFailed(never_taken) from refusal


def log_hold_recording(host):
    """HOST's recording of the holds of check_log_hold(), stopped and downloaded (profiler.stop(), profiler.download()),
    as a profiler_recording.Recording. Raises CheckFailed where the bytes are no recording."""
    stopped = profiler.stop(host)
    data = profiler.download(host, stopped[profiler.BYTES_KEY])
    try:
        return profiler_recording.read(data)
    except profiler_recording.RecordingError as error:
        raise CheckFailed("the recording cannot be read: %s" % error) from error


def check_log_hold(host):
    """HOST's profiler records (profiler.start(), every LOG_HOLD_PROFILE_PERIOD_US) while the core that writes the log
    file waits LOG_HOLD_ROUNDS times for LOG_HOLD_MS (LOG_HOLD_ROUTE), each followed by LOG_HOLD_MS and
    LOG_HOLD_MARGIN_SECONDS of waiting, so the hold has been taken and has ended. A refusal with REASON_LOG_HOLD_PENDING
    means the hold before was never taken. One request of LOG_HOLD_MS_MIN after the last round has to be accepted too,
    which proves the last hold was taken. The recording is then stopped and downloaded, and the longest gap between two
    begins of NEXT_FRAME_MARK_NAME in it has to stay under FRAME_GAP_MS_MAX (frame_gaps(), log_hold_failure()). The
    recording is stopped where a step fails. The line gives the holds, the frames counted and the two longest gaps:
    `3 holds of 2000 ms, 1432 frames, longest gap between two frames 34 ms, second longest 33 ms`. Raises CheckFailed with
    that text where the gap does not hold, and where a hold is not taken or no frame was recorded."""
    profiler.start(host, LOG_HOLD_PROFILE_PERIOD_US)
    try:
        for round_number in range(1, LOG_HOLD_ROUNDS + 1):
            log_hold_asked(host, LOG_HOLD_MS, "the log's writer has a hold it has not taken yet, so none was asked for"
                           if round_number == 1 else "the log's writer never took the hold of round %d" % (round_number - 1))
            time.sleep(LOG_HOLD_MS / MILLISECONDS_PER_SECOND + LOG_HOLD_MARGIN_SECONDS)
        log_hold_asked(host, LOG_HOLD_MS_MIN, "the log's writer never took the hold of round %d" % LOG_HOLD_ROUNDS)
    except BaseException:
        with contextlib.suppress(testloop.TestLoopError):
            profiler.stop(host)
        raise
    gaps = frame_gaps(log_hold_recording(host))
    text = log_hold_text(LOG_HOLD_ROUNDS, gaps)
    failure = log_hold_failure(gaps)
    if failure:
        raise CheckFailed("%s; %s" % (text, failure))
    return text


def listed_route(name):
    """The route of the entry NAME of the admin's list of files (LISTED_FILE_ROUTE_PREFIX)."""
    return LISTED_FILE_ROUTE_PREFIX + name


def refusal(host, path, data=None, method="GET", signed_in=True):
    """How HOST's admin refuses the request METHOD PATH with the body DATA: its status and its reason, as a pair, or
    None where the admin answers it. The request carries the session testloop.session() keeps where SIGNED_IN, and
    no session otherwise. A POST is sent once, as testloop.exchange() sends it; its answer's body is not kept."""
    headers = {"Cookie": testloop.session(host)} if signed_in else None
    try:
        testloop.exchange(host, path, data, method, headers=headers)
    except testloop.Refused as refused:
        return refused.status, refused.reason
    return None


def listed_download(host, name):
    """The file of the entry NAME downloaded from HOST's admin, signed in with the session testloop.session() keeps:
    its bytes and the name its answer gives it (DISPOSITION_FIELD), None for a field that is missing or does not
    match DISPOSITION_PATTERN. Returns None where the card does not hold the file (testloop.REASON_FILE_UNAVAILABLE)
    and raises testloop.Refused for any other refusal."""
    try:
        body, fields = testloop.exchange(host, listed_route(name), headers={"Cookie": testloop.session(host)})
    except testloop.Refused as refused:
        if refused.status == http.HTTPStatus.NOT_FOUND and refused.reason == testloop.REASON_FILE_UNAVAILABLE:
            return None
        raise
    given = DISPOSITION_PATTERN.match(fields.get(DISPOSITION_FIELD) or "")
    return body, given.group(1) if given else None


def upload(host, name, data):
    """Replaces the file of the entry NAME on HOST with DATA through the admin's POST of its route, signed in
    (testloop.request()), and sends it again where the connection fails, as the same bytes leave the same file."""
    testloop.request(host, listed_route(name), data, "POST", repeatable=True)


def refusal_problem(request_text, got, wanted):
    """The clause of the listed-files check's failure for REQUEST_TEXT, a request as `POST /api/file/log`, which HOST's
    admin refused as GOT (refusal()) where WANTED, a status and a reason, was to come; None where GOT is WANTED."""
    if got == wanted:
        return None
    answer = "an answer" if got is None else "%d %s" % got
    return "%s got %s, not %d %s" % (request_text, answer, wanted[0], wanted[1])


def check_listed_files(host):
    """The admin's list of files on HOST, signed in with the admin password, as an owner uses it from the admin's page:

    - a download without a session is refused with HTTPStatus.FORBIDDEN and testloop.REASON_PASSWORD_REQUIRED;
    - every entry of LISTED_UPLOADS and LISTED_DOWNLOADS the card holds downloads under the name it has there, and
      one it does not hold is named in the line and not made;
    - every file of LISTED_UPLOADS the card holds is uploaded with UPLOAD_MARK added and reads back so, and is then
      uploaded as it was, also where a step failed, and reads back byte for byte as it was;
    - an upload of the settings file that is empty is refused with HTTPStatus.BAD_REQUEST and REASON_UNREADABLE, and one
      of one byte more than SETTINGS_UPLOAD_BYTES_MAX with HTTPStatus.REQUEST_ENTITY_TOO_LARGE and REASON_TOO_LARGE;
    - every name of OUTSIDE_LIST_NAMES is refused with HTTPStatus.NOT_FOUND and REASON_NOT_FOUND for GET and for an
      empty POST, and so is an empty POST of every entry of LISTED_DOWNLOADS;
    - a POST of DIMENSION_ROM_BYTES, a whole ROM's size, to DIMENSION_ROM_ENTRY is refused with
      HTTPStatus.REQUEST_ENTITY_TOO_LARGE and REASON_TOO_LARGE, the frame's refusal of a body above its ceiling.

    Every refused upload is empty, above the settings file's ceiling, or sent to an entry that takes none, so none of
    them writes a file even where the admin answers it wrongly. The line and the failure name entries and sizes and never a file's bytes, as the Wi-Fi
    settings hold the network's password. Raises CheckFailed with every clause that did not hold, and testloop's
    errors where a download, an upload or putting a file back fails."""
    testloop.status(host)  # signs in again where the Pi started since its session was kept (testloop.request())
    problems = []
    problems.append(refusal_problem("GET %s without a session" % listed_route(SETTINGS_ENTRY),
                                    refusal(host, listed_route(SETTINGS_ENTRY), signed_in=False),
                                    (http.HTTPStatus.FORBIDDEN, testloop.REASON_PASSWORD_REQUIRED)))
    uploads = dict(LISTED_UPLOADS)
    originals = {}
    absent = []
    for name, file_name in LISTED_UPLOADS + LISTED_DOWNLOADS:
        download = listed_download(host, name)
        if download is None:
            absent.append(name)
            continue
        body, given = download
        if given != file_name:
            problems.append("%s downloads as %s, not as %s" % (name, given, file_name))
        if name in uploads:
            originals[name] = body
    try:
        for name, original in originals.items():
            upload(host, name, original + UPLOAD_MARK)
            download = listed_download(host, name)
            if download is None or download[0] != original + UPLOAD_MARK:
                problems.append("%s did not read back as it was uploaded" % name)
        if SETTINGS_ENTRY in originals:
            settings = listed_route(SETTINGS_ENTRY)
            oversized = OVERSIZED_UPLOAD_FILL * (SETTINGS_UPLOAD_BYTES_MAX + 1)
            problems.append(refusal_problem("an empty POST %s" % settings, refusal(host, settings, b"", "POST"),
                                            (http.HTTPStatus.BAD_REQUEST, REASON_UNREADABLE)))
            problems.append(refusal_problem("POST %s of %d bytes" % (settings, len(oversized)),
                                            refusal(host, settings, oversized, "POST"),
                                            (http.HTTPStatus.REQUEST_ENTITY_TOO_LARGE, REASON_TOO_LARGE)))
    finally:
        for name, original in originals.items():
            upload(host, name, original)
    for name, original in originals.items():
        download = listed_download(host, name)
        if download is None or download[0] != original:
            problems.append("%s did not read back as it was before the check" % name)
    not_found = (http.HTTPStatus.NOT_FOUND, REASON_NOT_FOUND)
    for name in OUTSIDE_LIST_NAMES:
        route = listed_route(name)
        problems.append(refusal_problem("GET %s" % route, refusal(host, route), not_found))
        problems.append(refusal_problem("an empty POST %s" % route, refusal(host, route, b"", "POST"), not_found))
    for name, _ in LISTED_DOWNLOADS:
        route = listed_route(name)
        problems.append(refusal_problem("an empty POST %s" % route, refusal(host, route, b"", "POST"), not_found))
    dimension_rom = listed_route(DIMENSION_ROM_ENTRY)
    whole_rom = OVERSIZED_UPLOAD_FILL * DIMENSION_ROM_BYTES
    problems.append(refusal_problem("POST %s of %d bytes" % (dimension_rom, len(whole_rom)),
                                    refusal(host, dimension_rom, whole_rom, "POST"),
                                    (http.HTTPStatus.REQUEST_ENTITY_TOO_LARGE, REASON_TOO_LARGE)))
    problems = [problem for problem in problems if problem]
    if problems:
        raise CheckFailed("; ".join(problems))
    text = "%d files downloaded under their names, %d uploaded and put back byte for byte, %d names outside the list " \
           "and %d uploads of a download refused" % (len(LISTED_UPLOADS) + len(LISTED_DOWNLOADS) - len(absent),
                                                    len(originals), len(OUTSIDE_LIST_NAMES), len(LISTED_DOWNLOADS))
    return text + ("; not on the card: %s" % ", ".join(absent) if absent else "")


def rom_keys(text):
    """The ROM keys of TEXT, a `previous.cfg` as bytes, as `[Section] key` in the file's order: every key of a section of
    ROM_KEY_PREFIXES that begins with its prefix. A line is a key where it holds `=`, its key is what stands before
    it without blanks, and a line `[Name]` begins the section Name."""
    keys = []
    section = None
    for line in text.decode(CONFIG_ENCODING).splitlines():
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1]
        elif "=" in stripped:
            key = stripped.split("=", 1)[0].strip()
            if any(section == wanted and key.startswith(prefix) for wanted, prefix in ROM_KEY_PREFIXES):
                keys.append("[%s] %s" % (section, key))
    return keys


def workspace_left(state):
    """Whether STATE says the NeXT no longer runs with its Workspace as the active application (workspace_shown()), as
    once the power key brought up the Power panel. Raises CheckFailed for a kernel whose state does not say what
    NeXTSTEP shows (screen_shown())."""
    return not workspace_shown(state)


def check_machine_roms(host, who):
    """A machine change through the admin on HOST for WHO's lease, signed in with the admin password, as the admin's
    page makes it, with the NeXT at its Workspace: `previous.cfg` (the listed file EMULATOR_CONFIG_ENTRY) holds ROM
    keys (rom_keys()) before it, POST MACHINE_ROUTE with MACHINE_CHANGE_TARGET answers REASON_MACHINE_RUNNING, and the
    file holds none after it, as the Python admin's `forget_roms()` leaves it. The NeXT then has to leave its Workspace
    within PANEL_WAIT_SECONDS, as NeXTSTEP shuts down through its power key, and come back to it as the new machine
    (wait_for_workspace()).

    The Pi's own file is then uploaded as it was, also where a step failed, and has to read back byte for byte. Where no
    step raised, NeXTSTEP is then shut down from its Power panel (power_off()) and the Pi restarted (testloop.restart())
    until the Workspace shows again, so the NeXT runs the Pi's own machine as before the check; where one raised,
    run_check() brings the NeXT back to its Workspace (after_failed_start()).
    Raises CheckFailed where the Workspace does not show before the change, where the file holds no ROM keys before it,
    and where a step did not hold."""
    testloop.status(host)  # signs in again where the Pi started since its session was kept (testloop.request())
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    download = listed_download(host, EMULATOR_CONFIG_ENTRY)
    if download is None:
        raise CheckFailed("the card holds no previous.cfg")
    original = download[0]
    before = rom_keys(original)
    if not before:
        raise CheckFailed("previous.cfg holds no ROM keys before the machine change")
    problems = []
    try:
        body = json.dumps({"machine": MACHINE_CHANGE_TARGET}).encode("utf-8")
        answer = json.loads(testloop.request(host, MACHINE_ROUTE, body, "POST"))
        if answer.get("reason") != REASON_MACHINE_RUNNING:
            problems.append("POST %s answered %s, not %s" % (MACHINE_ROUTE, answer.get("reason"),
                                                              REASON_MACHINE_RUNNING))
        changed = listed_download(host, EMULATOR_CONFIG_ENTRY)
        after = rom_keys(changed[0]) if changed else None
        if after is None:
            problems.append("previous.cfg is gone after the machine change")
        elif after:
            problems.append("previous.cfg still holds %s after the machine change" % ", ".join(after))
        started = time.monotonic()
        wait_on_state_stream(host, who, workspace_left, PANEL_WAIT_SECONDS,
                             "the NeXT did not leave its Workspace after the machine change")
        wait_for_workspace(host, who)
        changed_in = time.monotonic() - started
    finally:
        upload(host, EMULATOR_CONFIG_ENTRY, original)
    restored = listed_download(host, EMULATOR_CONFIG_ENTRY)
    if restored is None or restored[0] != original:
        problems.append("previous.cfg did not read back as it was before the check")
    power_off(host, who)
    testloop.restart(host)
    wait_for_workspace(host, who)
    if problems:
        raise CheckFailed("; ".join(problems))
    return ("%d ROM keys before the change to %s, none after it, its Workspace %d s after the change, and previous.cfg "
            "put back byte for byte and started again" % (len(before), MACHINE_CHANGE_TARGET, changed_in))


def first_scheduler_call(host):
    """What HOST's log since its start says of the first call Circle's scheduler took from a core other than 0, as a
    clause of the scheduler check's failure: the first line that holds SCHEDULER_LOG_MARK, in quotes, or that the log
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
    """No yield, sleep or wait for a set event reached Circle's scheduler from a core other than 0 since HOST started
    (scheduler_calls()). The scheduler contains such a call and logs the first from each return address with its
    core, so one that is counted has done no harm and still names a caller that has to go. Where the count is not 0,
    the failure quotes the first such line of HOST's log since its start (first_scheduler_call()); the count is the
    reason the check fails."""
    calls = scheduler_calls(testloop.system_state(host))
    if calls:
        raise CheckFailed("Circle's scheduler took %d yields, sleeps or waits from a core other than 0 since the Pi "
                          "started; %s" % (calls, first_scheduler_call(host)))
    return "no yield, sleep or wait from a core other than 0 since the Pi started"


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


def requests_taken(host, who):
    """Waits on HOST's stream of state events (wait_on_state_stream()), for WHO's lease, until no request of the
    admin's waits for the emulator (testloop.requests_taken()), so the drive it asked for is in previous.cfg and Previous
    takes the next native action. Raises CheckFailed where one still waits after REQUEST_WAIT_SECONDS."""
    wait_on_state_stream(host, who, testloop.requests_taken, REQUEST_WAIT_SECONDS,
                         "the emulator did not take the admin's request")


def check_restart(host, who):
    """NeXTSTEP shut down from its Power panel and the NeXT switched on again, timed step by step."""
    panel, off = power_off(host, who)
    start = switch_on(host, who)
    return "Power panel after %d s, switched off %d s after Return, Workspace %d s after it was switched on" % (
        panel, off, start)


def accepted_power_off(body):
    """Whether BODY, the poweroff route's answer (POWER_OFF_ROUTE), says that NeXTSTEP has gone and the Pi switches
    off now: `ok` true, POWER_OFF_REASON, POWER_OFF_ACTION, and the NeXT no longer running. An answer that is no JSON
    object is not."""
    try:
        answer = json.loads(body)
    except (ValueError, TypeError):
        return False
    return (isinstance(answer, dict) and answer.get(OK_MEMBER) is True
            and answer.get(REASON_MEMBER) == POWER_OFF_REASON and answer.get(ACTION_MEMBER) == POWER_OFF_ACTION
            and answer.get(RUNNING_MEMBER) is False)


def wait_until_silent(host):
    """Waits until HOST no longer answers its status (testloop.status_once()), asked every testloop.STATUS_POLL_SECONDS,
    and returns the seconds it took. Raises CheckFailed where it still answers POWER_OFF_SILENCE_WAIT_SECONDS on."""
    started = time.monotonic()
    deadline = started + POWER_OFF_SILENCE_WAIT_SECONDS
    while testloop.status_once(host) is not None:
        if time.monotonic() >= deadline:
            raise CheckFailed("%s still answered %d s after it said it switches off"
                              % (host, POWER_OFF_SILENCE_WAIT_SECONDS))
        time.sleep(testloop.STATUS_POLL_SECONDS)
    return time.monotonic() - started


def require_silence(host):
    """Raises CheckFailed where HOST answers its status (testloop.status_once()) within POWER_OFF_SILENT_SECONDS, asked
    every testloop.STATUS_POLL_SECONDS, as a Pi that restarted rather than switched off does, naming the boot it
    answers with."""
    started = time.monotonic()
    deadline = started + POWER_OFF_SILENT_SECONDS
    while time.monotonic() < deadline:
        answer = testloop.status_once(host)
        if answer is not None:
            raise CheckFailed("%s answered again %d s after it went silent, with boot %s, so it did not stay off"
                              % (host, time.monotonic() - started, answer.get(BOOT_MEMBER)))
        time.sleep(testloop.STATUS_POLL_SECONDS)


def wait_for_power_restored(host, boot_before):
    """Waits until HOST answers with a boot other than BOOT_BEFORE once its power was restored by hand, asked every
    testloop.STATUS_POLL_SECONDS (testloop.status_once()), and returns the seconds it took. Notes what is asked of
    whoever comes by the Pi first (POWER_RESTORE_REQUEST_FORMAT). Raises CheckFailed where it does not answer within
    POWER_RESTORE_WAIT_SECONDS, and where it answers with BOOT_BEFORE, as a Pi that never switched off would."""
    note(POWER_RESTORE_REQUEST_FORMAT % host)
    started = time.monotonic()
    deadline = started + POWER_RESTORE_WAIT_SECONDS
    while time.monotonic() < deadline:
        answer = testloop.status_once(host)
        if answer is not None:
            if answer.get(BOOT_MEMBER) == boot_before:
                raise CheckFailed("%s answered with the boot it had before it switched off" % host)
            return time.monotonic() - started
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise CheckFailed("%s did not answer within %d s of being switched off; its power was not restored"
                      % (host, POWER_RESTORE_WAIT_SECONDS))


def require_answer_before_power_off(host):
    """Raises CheckFailed unless HOST's log (testloop.read_log()) shows, between the last poweroff request
    (POWER_OFF_ROUTE) and the start after it, the server's line that the client took the whole answer and closed its
    end before the kernel's POWERING_OFF_MESSAGE (reboot_response.reset_timeline()), and no other line of the kernel's
    in its place. The failure quotes the request's segment of the log."""
    timeline = reboot_response.reset_timeline(testloop.read_log(host), reboot_response.server_lines(),
                                              POWER_OFF_ROUTE, POWERING_OFF_MESSAGE)
    if not timeline["response_before_reset"]:
        raise CheckFailed("the log of %s does not show the answer taken before %r: %s"
                          % (host, POWERING_OFF_MESSAGE, " | ".join(timeline["segment"]) or "no poweroff request"))


def check_poweroff(host, who):
    """The admin's poweroff route (POWER_OFF_ROUTE) with the NeXT at its Workspace: the answer, which has to say that
    NeXTSTEP has gone and the Pi switches off now (accepted_power_off()), the Pi then silent (wait_until_silent()) and
    staying so for longer than a restart takes (require_silence()), its power restored by hand
    (wait_for_power_restored()), its log, which has to show the answer taken before the kernel switched the Pi off
    (require_answer_before_power_off()), and the Workspace again (wait_for_workspace()). Every wait keeps WHO's lease.

    Raises CheckFailed before the request where the structured state does not say the NeXT runs with its Workspace
    (workspace_shown()), and where any step does not hold."""
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    boot_before = testloop.status(host).get(BOOT_MEMBER)
    answer_seconds = power_off_answer_seconds()
    sent = time.monotonic()
    body = testloop.request(host, POWER_OFF_ROUTE, b"", "POST", timeout=answer_seconds, repeatable=False,
                            answer_seconds=answer_seconds)
    answered = time.monotonic() - sent
    if not accepted_power_off(body):
        raise CheckFailed("the poweroff answer does not say the Pi switches off: %s"
                          % body.decode("utf-8", "replace"))
    with lease_kept(host, who):
        silent = wait_until_silent(host)
        require_silence(host)
        restored = wait_for_power_restored(host, boot_before)
    require_answer_before_power_off(host)
    started = time.monotonic()
    wait_for_workspace(host, who)
    return ("answered after %d s with NeXTSTEP shut down, silent %d s later and for %d s on, power restored by hand "
            "%d s after that, the log shows the answer taken before %r, Workspace %d s after the Pi answered again"
            % (answered, silent, POWER_OFF_SILENT_SECONDS, restored, POWERING_OFF_MESSAGE,
               time.monotonic() - started))


def signed_status(host, cookie):
    """HOST's status for the session COOKIE, a Cookie header, from a single attempt (testloop.exchange()), as the
    admin's page asks it: the status as a dict, or None where the attempt gets no answer or a refusal for another
    reason than testloop.REASON_PASSWORD_REQUIRED, as while the Pi restarts. Raises CheckFailed where the admin answers
    that COOKIE is not signed in."""
    try:
        body, _ = testloop.exchange(host, testloop.STATUS_ROUTE, repeatable=False, headers={"Cookie": cookie})
    except testloop.Refused as refused:
        if refused.reason == testloop.REASON_PASSWORD_REQUIRED:
            raise CheckFailed("%s asks the browser to sign in again" % host) from refused
        return None
    except testloop.TestLoopError:
        return None
    return json.loads(body)


def wait_for_signed_in_boot(host, cookie, boot_before, seconds):
    """Asks HOST's status for the session COOKIE every testloop.STATUS_POLL_SECONDS (signed_status()) until it names a
    boot other than BOOT_BEFORE. Returns that status, and whether an answer before it said that a restart is under way
    (POWER_MEMBER). Raises CheckFailed where the admin asks COOKIE to sign in again, and where no new boot answers
    within SECONDS."""
    announced = False
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        answer = signed_status(host, cookie)
        if answer is not None:
            if answer.get(BOOT_MEMBER) not in (None, boot_before):
                return answer, announced
            announced = announced or answer.get(POWER_MEMBER) == POWER_RESTART
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise CheckFailed("%s did not answer with a new boot within %d s" % (host, seconds))


def logged_sessions(host):
    """The count of sessions HOST's log says the restart before the running start kept (SESSIONS_KEPT_PATTERN, its
    last line in the start before, previous_start_text()), and the count the running start took back
    (SESSIONS_TAKEN_PATTERN, in the text since its banner, testloop.text_since_start()), each None where its line is
    missing."""
    current, older = testloop.read_log(host), testloop.read_older_log(host)
    kept = SESSIONS_KEPT_PATTERN.findall(previous_start_text(current, older))
    taken = SESSIONS_TAKEN_PATTERN.findall(testloop.text_since_start(current, older))
    return (int(kept[-1]) if kept else None), (int(taken[0]) if taken else None)


def restart_from_menu(host, model):
    """Answers Restart Previously in the Control Board of HOST, a Pi of the model MODEL as /api/status names it: the menu
    opened alone (open_menu_alone()), the entry opened (testloop.keys_to_open(), with the fan connector MODEL has), and
    its question answered with Tab, which goes from Cancel to the button that restarts, and Space
    (MenuInput::QuestionKey() in interface/f12/menu_input.cpp)."""
    open_menu_alone(host)
    press_keys(host, testloop.keys_to_open(testloop.ENTRY_RESTART_PREVIOUSLY, testloop.fan_connector(model))
               + [testloop.USAGE_TAB, testloop.USAGE_SPACE])


def restart_from_switched_off(host, who, model, while_shown=lambda: None):
    """Shuts NeXTSTEP down on HOST from its Power panel for WHO's lease (power_off()), as the Workspace menu's Power
    Off does, and answers Restart Previously in the Control Board opened from the Switched Off message that follows, on a Pi
    of the model MODEL as /api/status names it. WHILE_SHOWN, a function of no arguments, is called once the message
    shows and before F12 is pressed, for what a person reads off the message first; by default it does nothing.

    The message takes F12 to open the menu on the entry lit when the menu last closed (RunMenu() in
    interface/f12/front/menu_run.hpp), and once the menu closes the message ends and the NeXT starts again
    (interface/f12/front/message_front.cpp). So open_menu_alone()'s Escapes cannot be pressed there. The menu is opened
    alone and closed with one Escape before the Power panel, which leaves no entry lit, and after a state event says
    the message shows (testloop.next_switched_off()) one F12 opens it, and the entry is opened and its question
    answered as restart_from_menu() does."""
    open_menu_alone(host)
    testloop.key(host, testloop.USAGE_ESCAPE)
    wait_for_menu(host, False)
    power_off(host, who)
    wait_on_state_stream(host, who, testloop.next_switched_off, OFF_STATE_WAIT_SECONDS,
                         "the NeXT did not show that it is switched off")
    while_shown()
    testloop.key(host, testloop.USAGE_F12)
    wait_for_menu(host, True)
    press_keys(host, testloop.keys_to_open(testloop.ENTRY_RESTART_PREVIOUSLY, testloop.fan_connector(model))
               + [testloop.USAGE_TAB, testloop.USAGE_SPACE])


def restart_from_page(host, cookie):
    """Asks HOST to restart at once for the session COOKIE, as the admin page's Raspberry Pi window does
    (PI_REBOOT_ROUTE). The request is sent once, as a second would restart the Pi again, and an answer the restart
    cuts off is no failure, as the new boot tells whether it restarted."""
    try:
        testloop.exchange(host, PI_REBOOT_ROUTE, b"", "POST", repeatable=False, headers={"Cookie": cookie})
    except testloop.NoAnswer:
        pass


def restart_keeping_sign_in(host, who, cookie, restart, announced):
    """Restarts HOST with RESTART, a function of no arguments, with the NeXT at its Workspace, and requires the session
    COOKIE to be signed in through it: every status the session asks for answers it until the new boot does
    (wait_for_signed_in_boot()), within the longest a shutdown of NeXTSTEP takes (power_off_answer_seconds()) and
    testloop.RESTART_WAIT_SECONDS, while WHO's lease is kept. Where ANNOUNCED, a status before the new boot has to say
    the restart is under way. The log has to say the restart kept sessions and the new start took as many back
    (logged_sessions()). Then the Workspace has to show (wait_for_workspace()) and the activity stream has to give the
    cores' load (read_cores()). Returns the seconds from RESTART until the new boot answered, and the count of sessions
    kept.

    Raises CheckFailed where the Workspace does not show before RESTART, and where any step does not hold."""
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    before = signed_status(host, cookie)
    if before is None:
        raise CheckFailed("%s did not answer the status before the restart" % host)
    started = time.monotonic()
    restart()
    with lease_kept(host, who):
        _, said = wait_for_signed_in_boot(host, cookie, before.get(BOOT_MEMBER),
                                          power_off_answer_seconds() + testloop.RESTART_WAIT_SECONDS)
    answered = time.monotonic() - started
    if announced and not said:
        raise CheckFailed("no status before the new boot said %s %r" % (POWER_MEMBER, POWER_RESTART))
    kept, taken = logged_sessions(host)
    if not kept:
        raise CheckFailed("the log of the start before does not say the restart kept the admin's sessions")
    if taken != kept:
        raise CheckFailed("the restart kept %d sessions and the new start took back %s" % (kept, taken))
    wait_for_workspace(host, who)
    read_cores(host)
    return answered, kept


def check_restart_sign_in(host, who):
    """A browser signed in to HOST's admin stays signed in through three restarts that Previously performs
    (restart_keeping_sign_in()), each from the NeXT at its Workspace: Restart Previously in the Control Board, which shuts
    NeXTSTEP down first and has to be announced in the status (restart_from_menu()); NeXTSTEP shut down from its Power
    panel, as the Workspace menu's Power Off does, and then Restart Previously from the Switched Off message
    (restart_from_switched_off()); and the admin page's Raspberry Pi window, which restarts at once
    (restart_from_page()). The browser is a session of its own (testloop.another_session()), which signs out at the
    end, also where a step failed and the Pi answers."""
    cookie = testloop.another_session(host)
    model = testloop.status(host).get("model", "")
    restarts = (("Control Board", lambda: restart_from_menu(host, model), True),
                ("NeXT switched off", lambda: restart_from_switched_off(host, who, model), False),
                ("Raspberry Pi window", lambda: restart_from_page(host, cookie), False))
    parts = []
    try:
        for name, restart, announced in restarts:
            answered, kept = restart_keeping_sign_in(host, who, cookie, restart, announced)
            parts.append("%s: new boot after %d s, still signed in, %d sessions kept" % (name, answered, kept))
    finally:
        with contextlib.suppress(testloop.TestLoopError):
            testloop.sign_out(host, cookie)
    return "; ".join(parts)


def start_guard_numbers(root=testloop.ROOT):
    """The start guard's numbers as START_GUARD_HEADER under ROOT, the repository's root by default, defines them
    (header_number()): the count of starts at which the kernel leaves the admin off (STARTS_LIMIT_NAME), as an int, and
    the seconds after which a boot with the admin off clears it (PROOF_SECONDS_NAME). Raises CheckFailed where the
    header does not define one of them."""
    return (int(header_number(START_GUARD_HEADER, STARTS_LIMIT_NAME, root)),
            header_number(START_GUARD_HEADER, PROOF_SECONDS_NAME, root))


def restart_keeping_starts(host):
    """Asks HOST's admin to restart the Pi with its count of starts kept (KEEPING_STARTS_ROUTE) and returns the count it
    answers, which the next boot reads. The request is sent once, as a second one would restart the Pi again. Raises
    CheckFailed where the answer holds no count, and testloop.Refused where the admin refuses the request, as a
    release's admin, which has no such route, does."""
    body = testloop.request(host, KEEPING_STARTS_ROUTE, b"", "POST", repeatable=False)
    try:
        starts = json.loads(body).get(STARTS_MEMBER)
    except (ValueError, TypeError, AttributeError):
        starts = None
    if not isinstance(starts, int) or isinstance(starts, bool):
        raise CheckFailed("the restart that keeps the count of starts answered no count: %s"
                          % body.decode("utf-8", "replace"))
    return starts


def previous_start_text(current, older):
    """The text of the start before the last in the logs CURRENT, the file the kernel writes now, and OLDER, the file
    before it ("" for none): from the line of its banner (testloop.START_BANNER_MARK) up to the line of the last
    start's banner. The kernel renames a full log and begins an empty one, so the two are read as one text, OLDER
    first. Raises CheckFailed where they hold the banners of fewer than two starts."""
    text = older + current
    last = text.rfind(testloop.START_BANNER_MARK)
    before = text.rfind(testloop.START_BANNER_MARK, 0, last) if last >= 0 else -1
    if before < 0:
        raise CheckFailed('the logs do not hold the banners of two starts ("%s")' % testloop.START_BANNER_MARK)
    return text[text.rfind("\n", 0, before) + 1:text.rfind("\n", 0, last) + 1]


def wait_through_off_boot(host, boot_before, proof_seconds):
    """Waits until HOST answers its status (testloop.status_once()) with a boot other than BOOT_BEFORE, the boot that
    asked for the restart into a boot with the admin off, asked every testloop.STATUS_POLL_SECONDS, and returns the
    seconds it was silent before. It answers with BOOT_BEFORE while NeXTSTEP shuts down, and such an answer starts the
    silence anew. The wait takes PROOF_SECONDS, the off boot's run until it clears the count, and twice the longest a
    shutdown of NeXTSTEP takes (power_off_answer_seconds()), one before the restart into the off boot and one before
    the off boot's own restart, and testloop.RESTART_WAIT_SECONDS for the Pi to answer after that.

    Raises CheckFailed where HOST answers with a new boot after fewer than PROOF_SECONDS silent, as a Pi whose admin was
    not left off does, and where it does not answer with a new boot within the wait."""
    started = time.monotonic()
    deadline = started + proof_seconds + 2 * power_off_answer_seconds() + testloop.RESTART_WAIT_SECONDS
    silent_since = None
    while time.monotonic() < deadline:
        answer = testloop.status_once(host)
        now = time.monotonic()
        if answer is None:
            silent_since = now if silent_since is None else silent_since
        elif answer.get(BOOT_MEMBER) == boot_before:
            silent_since = None
        else:
            silent = 0 if silent_since is None else now - silent_since
            if silent < proof_seconds:
                raise CheckFailed("%s answered again with boot %s after %d s silent, fewer than the %d s a boot with "
                                  "the admin off runs, so its admin was not left off"
                                  % (host, answer.get(BOOT_MEMBER), silent, proof_seconds))
            return silent
        time.sleep(testloop.STATUS_POLL_SECONDS)
    raise CheckFailed("%s did not answer with a new boot within %d s of the restart into a boot with the admin off"
                      % (host, deadline - started))


def require_off_boot_log(host, starts, proof_seconds):
    """Raises CheckFailed unless HOST's log of the start before the last (previous_start_text() over
    testloop.read_log() and testloop.read_older_log()) holds, in this order, the kernel's line that it left the admin
    off after STARTS starts (ADMIN_LEFT_OFF_FORMAT), AdminOffTask's line that it cleared the count after PROOF_SECONDS
    (OFF_BOOT_CLEARED_FORMAT), and its line that the test build restarts the Pi (OFF_BOOT_RESTART_LINE). The failure
    names the first line that is missing."""
    text = previous_start_text(testloop.read_log(host), testloop.read_older_log(host))
    position = 0
    for line in (ADMIN_LEFT_OFF_FORMAT % starts, OFF_BOOT_CLEARED_FORMAT % proof_seconds, OFF_BOOT_RESTART_LINE):
        found = text.find(line, position)
        if found < 0:
            raise CheckFailed("the log of the boot with the admin off does not hold %r after the lines before it"
                              % line)
        position = found + len(line)


def check_start_guard(host, who):
    """The admin's start counter (START_GUARD_HEADER) on a test build, with the NeXT at its Workspace: the Pi restarted
    with the count kept (restart_keeping_starts()), each time from its Workspace (wait_for_workspace()), until the count
    answered reaches the limit (start_guard_numbers()), each count one higher than the one before, as each boot counts
    its start; the Pi then silent for the seconds a boot with the admin off runs before it clears the count, and
    answering again with a new boot (wait_through_off_boot()); its log of the off boot (require_off_boot_log()); and the
    Workspace again. A count that is not one higher means a boot ran long enough to prove itself before its restart.
    Every wait but the last keeps WHO's lease, and the count is none again at the end.

    Raises CheckFailed before the first restart where the structured state does not say the NeXT runs with its
    Workspace (workspace_shown()), and where any step does not hold."""
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    limit, proof_seconds = start_guard_numbers()
    counts = []
    with lease_kept(host, who):
        while True:
            boot_before = testloop.status(host).get(BOOT_MEMBER)
            starts = restart_keeping_starts(host)
            if counts and starts != counts[-1] + 1:
                raise CheckFailed("the count of starts was %d at the boot after a restart that kept %d, not %d, so a "
                                  "boot ran %d s and proved itself before its restart"
                                  % (starts, counts[-1], counts[-1] + 1, proof_seconds))
            counts.append(starts)
            if starts >= limit:
                break
            testloop.wait_for_new_boot(host, boot_before)
            wait_for_workspace(host, who)
        silent = wait_through_off_boot(host, boot_before, proof_seconds)
    require_off_boot_log(host, starts, proof_seconds)
    started = time.monotonic()
    wait_for_workspace(host, who)
    return ("the count kept at %s through %d restarts, the admin left off at the boot after, silent %d s, the log shows "
            "it left off after %d starts, the count cleared after %d s and the Pi restarted, Workspace %d s after the "
            "Pi answered again" % (", ".join(str(count) for count in counts), len(counts), silent, starts,
                                   proof_seconds, time.monotonic() - started))


def kiosk_request(host, route, answer_seconds):
    """Sends the kiosk's ROUTE (KIOSK_RESTART_ROUTE, KIOSK_STOP_ROUTE or KIOSK_START_ROUTE) to HOST once, with no body,
    gives it ANSWER_SECONDS for its answer, and returns the seconds the answer took. Raises CheckFailed where the
    answer does not say `ok` true, and quotes it."""
    sent = time.monotonic()
    body = testloop.request(host, route, b"", "POST", timeout=answer_seconds, repeatable=False,
                            answer_seconds=answer_seconds)
    took = time.monotonic() - sent
    try:
        answer = json.loads(body)
    except (ValueError, TypeError):
        answer = None
    if not isinstance(answer, dict) or answer.get(OK_MEMBER) is not True:
        raise CheckFailed("%s answered %s" % (route, body.decode("utf-8", "replace")))
    return took


def blinking_cursor(host, folder):
    """Where a text cursor blinks on HOST's screen, as (left, top, right, bottom), or None where none does: a
    screenshot compared with one taken every CURSOR_LOOK_EVERY_SECONDS after it for up to CURSOR_LOOK_SECONDS
    (differences(), with the pictures and the difference in FOLDER), until the two differ in no more than
    CURSOR_WIDTH_MAX by CURSOR_HEIGHT_MAX pixels. The pictures end left of the dock (screen_only()), whose clock
    changes too."""
    first = screen_only(testloop.screenshot(host))
    deadline = time.monotonic() + CURSOR_LOOK_SECONDS
    while time.monotonic() < deadline:
        time.sleep(CURSOR_LOOK_EVERY_SECONDS)
        _, box = differences(first, screen_only(testloop.screenshot(host)), folder)
        if box is not None and box[2] - box[0] <= CURSOR_WIDTH_MAX and box[3] - box[1] <= CURSOR_HEIGHT_MAX:
            return box
    return None


def check_kiosk_stop(host, who):
    """The admin's stop (KIOSK_STOP_ROUTE) of a young NeXT whose Workspace shows with a text cursor blinking on it,
    which never lets the screen stand still. The admin's restart (KIOSK_RESTART_ROUTE) makes the NeXT young, the check
    waits for its Workspace and its cursor (blinking_cursor()), and the stop then has to be answered before the NeXT
    is BOOTED_AFTER_NAME old (NEXT_AGE_MEMBER): the kiosk gave NeXTSTEP its power key once the Workspace showed. The
    admin's start (KIOSK_START_ROUTE) then lets the NeXT come back to its Workspace, also where the stop failed. Every
    wait keeps WHO's lease.

    Raises CheckFailed before the restart where the structured state does not say the NeXT runs with its Workspace
    (workspace_shown()), before the stop where no cursor blinks or the NeXT is not younger than BOOTED_AFTER_NAME, and
    where any step does not hold."""
    if not workspace_shown(testloop.system_state(host)):
        raise CheckFailed("the Workspace is not on the screen")
    answer_seconds = power_off_answer_seconds()
    booted_after = header_number(KIOSK_HEADER, BOOTED_AFTER_NAME)
    with lease_kept(host, who):
        kiosk_request(host, KIOSK_RESTART_ROUTE, answer_seconds)
    wait_for_workspace(host, who)
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "kiosk-stop")
    try:
        cursor = blinking_cursor(host, folder)
    finally:
        shutil.rmtree(folder)
    if cursor is None:
        raise CheckFailed("no text cursor blinks on the Workspace within %d s, so the stop cannot show whether the "
                          "kiosk waits for a still screen" % CURSOR_LOOK_SECONDS)
    age = testloop.status(host).get(NEXT_AGE_MEMBER)
    if not isinstance(age, int) or age >= booted_after:
        raise CheckFailed("the NeXT is %s s old after the restart, not younger than %d s" % (age, booted_after))
    try:
        with lease_kept(host, who):
            stopped = kiosk_request(host, KIOSK_STOP_ROUTE, answer_seconds)
    finally:
        started = time.monotonic()
        kiosk_request(host, KIOSK_START_ROUTE, answer_seconds)
        wait_for_workspace(host, who)
    if age + stopped >= booted_after:
        raise CheckFailed("the stop of a NeXT %d s old was answered after %d s, once it was %d s old, so the kiosk held "
                          "the power key back as for a NeXT that starts, which it may for %d s"
                          % (age, stopped, age + stopped, booted_after))
    return ("a text cursor blinks at %d,%d on the Workspace of a NeXT %d s old, the stop answered after %d s, before "
            "the NeXT was %d s old, Workspace %d s after the start"
            % (cursor[0], cursor[1], age, stopped, booted_after, time.monotonic() - started))


def with_setting(text, key, value):
    """TEXT, the bytes of the settings file (SETTINGS_ROUTE), with KEY set to VALUE: every line that sets KEY left out,
    as ReadSettingsFile() in core/settings/settings_table.cpp reads a line, its key without the spaces and tabs around
    it, and one line `KEY=VALUE` added at the end with SETTINGS_LINE_END. A last line without its line end gets one
    first. Every other line stays as it stood."""
    name = key.encode("ascii")
    kept = [line for line in text.splitlines(keepends=True) if setting_key(line) != name]
    if kept and not kept[-1].endswith(LINE_ENDS):
        kept[-1] += SETTINGS_LINE_END
    return b"".join(kept) + name + SETTING_SEPARATOR + value.encode("ascii") + SETTINGS_LINE_END


def setting_key(line):
    """The key LINE, a line of the settings file in bytes, sets, without the spaces and tabs around it, as
    ReadSettingsFile() in core/settings/settings_table.cpp reads it, or None where the line sets none."""
    if SETTING_SEPARATOR not in line:
        return None
    return line.split(SETTING_SEPARATOR, 1)[0].strip()


def admin_notifications(host):
    """How many admin notifications HOST's admin has posted since the Pi started, its address and its claim code, from
    the structured state (NOTIFICATIONS_MEMBER, ADMIN_NOTIFICATIONS_MEMBER)."""
    return testloop.system_state(host)[NOTIFICATIONS_MEMBER][ADMIN_NOTIFICATIONS_MEMBER]


def address_notifications(host):
    """How many admin notifications HOST has posted once its network is up (wait_for_network_lines()) and the address
    has had ADDRESS_WAIT_SECONDS to come (admin_notifications()). The count is read every testloop.STATUS_POLL_SECONDS
    and returned as soon as it is above 0, so a start that shows the address does not wait out the seconds."""
    wait_for_network_lines(host)
    deadline = time.monotonic() + ADDRESS_WAIT_SECONDS
    while True:
        count = admin_notifications(host)
        if count > 0 or time.monotonic() >= deadline:
            return count
        time.sleep(testloop.STATUS_POLL_SECONDS)


def check_address(host, who):
    """The admin's address at each start (ADDRESS_SETTING): the settings file with it on, the Pi started again
    (restart_pi()), and an admin notification posted (address_notifications()); then with it off, the Pi started again,
    and none posted. The Pi's own settings file is put back and the Pi started once more, also where a step failed, as
    the kernel writes its settings from memory and would otherwise write the setting of the last step back. A Pi whose
    admin has no password shows its claim code either way, so the check needs a Pi with one.

    Raises CheckFailed where the address does not come with the setting on or comes with it off, and what restart_pi()
    raises."""
    commit = testloop.status(host).get("commit")
    original = testloop.request(host, SETTINGS_ROUTE)
    counts = {}
    try:
        for value in (SETTING_ON, SETTING_OFF):
            note("%s=%s on %s" % (ADDRESS_SETTING, value, host))
            testloop.request(host, SETTINGS_ROUTE, with_setting(original, ADDRESS_SETTING, value), "POST",
                             repeatable=True)
            restart_pi(host, who, commit, False)
            counts[value] = address_notifications(host)
    finally:
        note("the settings file of %s goes back" % host)
        testloop.request(host, SETTINGS_ROUTE, original, "POST", repeatable=True)
        restart_pi(host, who, commit, False)
    if counts[SETTING_ON] < 1:
        raise CheckFailed("no admin notification came at the start with %s=%s" % (ADDRESS_SETTING, SETTING_ON))
    if counts[SETTING_OFF] > 0:
        raise CheckFailed("%d admin notification(s) came at the start with %s=%s"
                          % (counts[SETTING_OFF], ADDRESS_SETTING, SETTING_OFF))
    return "the address came with %s=%s (%d notification(s)) and not with %s=%s" % (
        ADDRESS_SETTING, SETTING_ON, counts[SETTING_ON], ADDRESS_SETTING, SETTING_OFF)


def stored_place(text):
    """The value of PANEL_PLACE_KEY in TEXT, the bytes of the settings file (file_values()), or None where it holds
    none."""
    return file_values(text).get((None, PANEL_PLACE_KEY))


def place_text(frame):
    """The value PANEL_PLACE_KEY is saved with for a panel whose frame is FRAME, (left, top, right, bottom): its top
    left corner as `column,row` (PanelPlaceTextOf() in interface/f12/panel_place.hpp)."""
    return "%d%s%d" % (frame[0], PANEL_PLACE_SEPARATOR, frame[1])


def shifted_frame(frame, shift):
    """FRAME, (left, top, right, bottom), moved by SHIFT, (across, down)."""
    return frame[0] + shift[0], frame[1] + shift[1], frame[2] + shift[0], frame[3] + shift[1]


def open_startup(host, fan_connector):
    """Opens the Control Board on HOST alone with its pointer in the top left corner of its picture
    (open_menu_with_pointer_home()), opens Startup with the focus on its first control (testloop.keys_to_open(),
    PANEL_PLACE_ENTRY, with FAN_CONNECTOR, whether HOST's menu shows Cooling...), and returns the menu's picture once it
    is steady (steady_picture()) and the panel's frame in it (panel_frame()). Raises CheckFailed where no panel shows."""
    open_menu_with_pointer_home(host)
    press_keys(host, testloop.keys_to_open(PANEL_PLACE_ENTRY, fan_connector))
    picture = steady_picture(host)
    frame = panel_frame(picture)
    if frame is None:
        raise CheckFailed("the Startup panel did not show")
    return picture, frame


def saved_place(host, expected):
    """The settings file's bytes on HOST once its PANEL_PLACE_KEY holds EXPECTED, a value or None for no value
    (settled_file()). Raises CheckFailed with the value it holds where it does not hold EXPECTED within
    SAVE_WAIT_SECONDS."""
    text = settled_file(host, SETTINGS_ROUTE, lambda saved: stored_place(saved) == expected)
    if text is None:
        raise CheckFailed("the settings file keeps %s=%s rather than %s"
                          % (PANEL_PLACE_KEY, stored_place(testloop.request(host, SETTINGS_ROUTE)), expected))
    return text


def panel_place_put_back(host, who, commit, originals, written):
    """Puts HOST's settings file and previous.cfg back as ORIGINALS (menu_files_put_back()) and, where WRITTEN, where
    the menu saved a place the files from before do not hold, starts the Pi again for WHO's lease into COMMIT
    (restart_pi()), as the kernel keeps the place in memory and would save it again. Says how that went, as a clause."""
    put_back = menu_files_put_back(host, originals)
    if not written:
        return put_back
    try:
        restart_pi(host, who, commit, False)
    except testloop.TestLoopError as failure:
        return "%s; the Pi did not start again: %s" % (put_back, failure)
    return "%s, and the Pi started again" % put_back


def move_startup(host, opened, frame, folder):
    """Drags the Startup panel on HOST, open in the menu's picture OPENED at FRAME (open_startup()) with the pointer in
    its corner, by its title bar by PANEL_DRAG_PIXELS: the pointer is taken to the bar (pointer_to()) and the drag's
    mouse units are the pixels over the pixels a unit moved the pointer there (return_units()). Returns the panel's
    frame once the picture is steady (steady_picture()) and the pixels in which the panel differs from before, with the
    pointer's box left out (differences()). The pictures are files in FOLDER.

    Raises CheckFailed where the panel is gone, did not move, changed its size or went outside the picture."""
    width, height, _ = screens.picture(opened)
    _, tip, scale = pointer_to(host, opened, pointer_target((frame[0], frame[1], frame[2] - frame[0])), folder)
    drag(host, *return_units(PANEL_DRAG_PIXELS, scale))
    moved = steady_picture(host)
    moved_to = panel_frame(moved)
    if moved_to is None:
        raise CheckFailed("the Startup panel is gone after its title bar was dragged; pictures in %s" % folder)
    shift = (moved_to[0] - frame[0], moved_to[1] - frame[1])
    if moved_to != shifted_frame(frame, shift):
        raise CheckFailed("the Startup panel at %s came out as %s after the drag; pictures in %s"
                          % (frame, moved_to, folder))
    if shift == (0, 0):
        raise CheckFailed("the Startup panel at %s did not move when its title bar was dragged; pictures in %s"
                          % (frame, folder))
    if moved_to[0] < 0 or moved_to[1] < 0 or moved_to[2] > width or moved_to[3] > height:
        raise CheckFailed("the Startup panel went outside the %dx%d picture to %s; pictures in %s"
                          % (width, height, moved_to, folder))
    relative_tip = (tip[0] - frame[0], tip[1] - frame[1])
    count, box = differences(crop(opened, frame), crop(moved, moved_to), folder, [pointer_box(relative_tip)])
    if count:
        raise CheckFailed("the Startup panel moved by %d,%d, and %d of its pixels differ within %s; pictures in %s"
                          % (shift[0], shift[1], count, box, folder))
    return moved_to


def require_panel_at(host, fan_connector, opened, frame, where, folder):
    """Opens Startup on HOST (open_startup()) and requires it at FRAME, pixel for pixel the panel of OPENED's at its
    first place (differences()), with WHERE saying when, as a clause of a failure. Closes the menu with the panel open
    (escape_until_closed()), so that F12 opens it alone again. Raises CheckFailed where it opens elsewhere or differs; the pictures are files in FOLDER."""
    reopened, reopened_frame = open_startup(host, fan_connector)
    if reopened_frame != frame:
        raise CheckFailed("the Startup panel opened at %s %s, not at %s; pictures in %s"
                          % (reopened_frame, where, frame, folder))
    first = panel_frame(opened)
    count, box = differences(crop(opened, first), crop(reopened, reopened_frame), folder)
    if count:
        raise CheckFailed("the Startup panel opened at %s %s, and %d of its pixels differ within %s; pictures in %s"
                          % (frame, where, count, box, folder))
    escape_until_closed(host)


def check_panel_place(host, who):
    """The Control Board's Startup panel dragged by its title bar and opened again where it was left, after a restart too.

    The NeXT has to run in NeXTSTEP with no menu showing (require_nextstep_without_menu()), and the settings file and
    previous.cfg are kept. Startup is opened (open_startup()) and dragged by PANEL_DRAG_PIXELS (move_startup()): it has
    to move, stay inside the picture and be the same panel pixel for pixel. Closing the menu has to save its top left
    corner as PANEL_PLACE_KEY (saved_place()). The Pi is started again (restart_pi()), and Startup has to open where it
    was left (require_panel_at()). The two files are then put back and the Pi started once more
    (panel_place_put_back()), after which Startup has to open where it first was. A step that fails puts them back as
    well, and says so with how the menu was closed (menu_closed()). The pictures are kept in a folder of their own only
    where a step failed."""
    require_nextstep_without_menu(host)
    originals = {route: testloop.request(host, route) for route in (SETTINGS_ROUTE, EMULATOR_CONFIG_ROUTE)}
    first_place = stored_place(originals[SETTINGS_ROUTE])
    status = testloop.status(host)
    commit = status.get("commit")
    fan_connector = testloop.fan_connector(status.get("model", ""))
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % "panel-place")
    written = False
    try:
        opened, frame = open_startup(host, fan_connector)
        moved_to = move_startup(host, opened, frame, folder)
        close_menu(host)
        written = True
        saved_place(host, place_text(moved_to))
        restart_pi(host, who, commit, False)
        require_panel_at(host, fan_connector, opened, moved_to, "after a restart", folder)
        saved_place(host, place_text(moved_to))
        restored = panel_place_put_back(host, who, commit, originals, written)
        written = False
        require_panel_at(host, fan_connector, opened, frame, "once the files were put back", folder)
        saved_place(host, first_place)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s; %s" % (failure, menu_closed(host),
                                          panel_place_put_back(host, who, commit, originals, written))) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with its menu closed and its files and memory as they were.
        menu_closed(host)
        panel_place_put_back(host, who, commit, originals, written)
        raise
    shutil.rmtree(folder)
    shift = (moved_to[0] - frame[0], moved_to[1] - frame[1])
    return ("Startup %dx%d dragged from %d,%d by %d,%d, the same pixel for pixel, %s=%s saved, opened there after a "
            "restart and at %d,%d again once the files were put back (%s); %s"
            % (frame[2] - frame[0], frame[3] - frame[1], frame[0], frame[1], shift[0], shift[1], PANEL_PLACE_KEY,
               place_text(moved_to), frame[0], frame[1], restored, menu_files_put_back(host, originals)))


def wifi_fault(wifi):
    """What in WIFI, the network as read_wifi_network() reads it, the wifi check cannot type or the Network panel would
    refuse, as a clause of a failure's message, or None where it takes all of it. The name and the password have to be
    typed by keys of a US keyboard (testloop.typed_keys()) and hold none of WIFI_QUOTED_CHARACTERS; the name has to hold
    1 to WIFI_NAME_BYTES_MAX bytes and the password WIFI_PASSWORD_BYTES_MIN to WIFI_PASSWORD_BYTES_MAX, as
    WifiConfigFault() in core/network/wifi_config.hpp takes them. The clause names the entry and never a character of
    it, so it never shows the password."""
    for line in WIFI_SECRET_KEYS:
        try:
            testloop.typed_keys(wifi[line])
        except testloop.TestLoopError:
            return "the %s holds a character no key of a US keyboard types" % line
        if any(character in wifi[line] for character in WIFI_QUOTED_CHARACTERS):
            return "the %s holds a character the Wi-Fi file escapes" % line
    if not 1 <= len(wifi["name"]) <= WIFI_NAME_BYTES_MAX:
        return "the name has to hold 1 to %d characters" % WIFI_NAME_BYTES_MAX
    if not WIFI_PASSWORD_BYTES_MIN <= len(wifi["password"]) <= WIFI_PASSWORD_BYTES_MAX:
        return "the password has to hold %d to %d characters" % (WIFI_PASSWORD_BYTES_MIN, WIFI_PASSWORD_BYTES_MAX)
    return None


def secret_values(text, keys):
    """The values KEYS, key names, have in TEXT, the lines of an environment file such as SECRETS_FILE: a dict from
    each key the text sets to its value. A key set twice has the value of its last line, as in a shell. Each value is
    parsed as the shell quotes it (shlex.split()) and has to come out as one word; nothing in it is expanded or run,
    and lines of other keys are passed over unread. Raises CheckFailed where a value of KEYS is not one word, naming
    the key and never the value."""
    values = {}
    for line in text.splitlines():
        found = SECRET_LINE.match(line)
        if found is None or found.group(1) not in keys:
            continue
        try:
            words = shlex.split(found.group(2), comments=True)
        except ValueError:
            words = []
        if len(words) != 1:
            raise CheckFailed("the value of %s is not one word as the shell quotes it" % found.group(1))
        values[found.group(1)] = words[0]
    return values


def read_wifi_network(path=SECRETS_FILE):
    """The Wi-Fi network the wifi check joins, read from PATH (SECRETS_FILE): a dict from each entry of
    WIFI_SECRET_KEYS, `name` and `password`, to the value of its key (secret_values()). Raises CheckFailed where the
    file cannot be read, lacks one of the keys, or holds a value the check cannot type or the Network panel would
    refuse (wifi_fault()). The failure names keys and entries and never shows a value."""
    try:
        with open(path, encoding="utf-8") as file:
            text = file.read()
    except OSError as error:
        raise CheckFailed("the Wi-Fi network cannot be read from %s: %s" % (path, error.strerror)) from error
    values = secret_values(text, set(WIFI_SECRET_KEYS.values()))
    missing = [key for key in WIFI_SECRET_KEYS.values() if key not in values]
    if missing:
        raise CheckFailed("%s sets no %s" % (path, " and no ".join(missing)))
    wifi = {line: values[key] for line, key in WIFI_SECRET_KEYS.items()}
    fault = wifi_fault(wifi)
    if fault is not None:
        raise CheckFailed("%s: %s" % (path, fault))
    return wifi


def wifi_country(text):
    """The country the Pi's Network panel shows in Country for TEXT, the bytes of its Wi-Fi file or None where the card
    has none: the value of the file's last `country` line (WIFI_COUNTRY_LINE), or WIFI_COUNTRY_DEFAULT where there is
    no file or no such line, as ParseWifiConfig() in core/network/wifi_config.cpp reads it."""
    if text is None:
        return WIFI_COUNTRY_DEFAULT
    found = WIFI_COUNTRY_LINE.findall(text.decode("utf-8", "replace"))
    return found[-1] if found else WIFI_COUNTRY_DEFAULT


def keys_to_network():
    """The keys, as (usage, shift) pairs in the order they are pressed, that open the Network panel from the Control Board
    shown alone with no entry lit: the Downs to its entry Network... (testloop.downs_to(), testloop.ENTRY_NETWORK) and
    Return, which opens the panel with the focus on Connection, its first control (MenuInput::OpenLit() in
    interface/f12/menu_input.cpp)."""
    return ([(testloop.USAGE_DOWN, False)] * testloop.downs_to(testloop.ENTRY_NETWORK)
            + [(testloop.USAGE_RETURN, False)])


def keys_to_join(wifi):
    """The keys, as (usage, shift) pairs in the order they are pressed, that choose the network WIFI in the Network
    panel with the focus on Connection (keys_to_network()): WIFI_RIGHTS Rights, which choose Wi-Fi, and
    testloop.TABS_TO_WIFI_NAME Tabs to Name; then through the entries of WIFI_ENTRY_ORDER, with Return between two,
    which goes on to the next and changes nothing (MenuInput::ControlKey() there): in each entry of WIFI_SECRET_KEYS,
    Delete, which empties it, and its value typed (testloop.typed_keys()), and every other entry, Country, left as it
    is. The focus stays in Password, the last."""
    keys = ([(testloop.USAGE_RIGHT, False)] * WIFI_RIGHTS
            + [(testloop.USAGE_TAB, False)] * testloop.TABS_TO_WIFI_NAME)
    for index, line in enumerate(WIFI_ENTRY_ORDER):
        if index:
            keys.append((testloop.USAGE_RETURN, False))
        if line in WIFI_SECRET_KEYS:
            keys += [(testloop.USAGE_DELETE, False)] + testloop.typed_keys(wifi[line])
    return keys


def keys_to_scan():
    """The keys, as (usage, shift) pairs in the order they are pressed, that press Scan in the Network panel with the
    focus on Connection (keys_to_network()): Shift-Tab, which takes the focus back from the first control to the last,
    Scan, and Space, which presses it (MenuInput::ControlKey() in interface/f12/menu_input.cpp)."""
    return [(testloop.USAGE_TAB, True), (testloop.USAGE_SPACE, False)]


def press_typed(host, keys):
    """Presses KEYS, (usage, shift) pairs, on HOST one after the other: each key alone (testloop.key()), or with Shift
    held where its pair says so (testloop.key_with_shift())."""
    for usage, shift in keys:
        if shift:
            testloop.key_with_shift(host, usage)
        else:
            testloop.key(host, usage)


def wifi_file(host):
    """HOST's Wi-Fi file (WIFI_ROUTE) as bytes, or None where the card has none, which the admin answers with
    testloop.REASON_FILE_UNAVAILABLE. Raises what testloop.request() raises for any other answer."""
    try:
        return testloop.request(host, WIFI_ROUTE)
    except testloop.Refused as refused:
        if refused.reason == testloop.REASON_FILE_UNAVAILABLE:
            return None
        raise


def wifi_file_fault(text, wifi):
    """What TEXT, the bytes of the Wi-Fi file, lacks of the network WIFI, its name and password with the country the Pi
    had (wifi_country()), as a clause of a failure's message, or None where it holds the country, the name and the
    password each on a line of its own (WIFI_COUNTRY_LINE_FORMAT, WIFI_NAME_LINE_FORMAT, WIFI_PASSWORD_LINE_FORMAT),
    with the tabs and spaces around a line left out. The clause names the line that is missing and never shows the
    file, which holds the password."""
    if text is None:
        return "the card has no Wi-Fi file"
    lines = [line.strip() for line in text.decode("utf-8", "replace").splitlines()]
    for line, line_format in (("country", WIFI_COUNTRY_LINE_FORMAT), ("name", WIFI_NAME_LINE_FORMAT),
                              ("password", WIFI_PASSWORD_LINE_FORMAT)):
        if line_format % wifi[line] not in lines:
            return "the Wi-Fi file has no line with the network's %s" % line
    return None


def require_wifi_written(host, wifi):
    """Waits until HOST's Wi-Fi file holds the network WIFI (wifi_file_fault()) and its settings file says
    network=wifi (NETWORK_SETTING, WIFI_NETWORK), as the Control Board writes both as it closes (Finish() in
    interface/f12/front/menu_front.cpp), asking every testloop.POLL_SECONDS. Raises CheckFailed with what is missing
    after WIFI_WRITE_WAIT_SECONDS."""
    deadline = time.monotonic() + WIFI_WRITE_WAIT_SECONDS
    while True:
        fault = wifi_file_fault(wifi_file(host), wifi)
        if fault is None:
            network = setting_value(testloop.request(host, SETTINGS_ROUTE), NETWORK_SETTING)
            if network != WIFI_NETWORK:
                fault = "the settings file says %s=%s rather than %s" % (NETWORK_SETTING, network, WIFI_NETWORK)
        if fault is None:
            return
        if time.monotonic() >= deadline:
            raise CheckFailed("%s %d s after the menu closed" % (fault, WIFI_WRITE_WAIT_SECONDS))
        time.sleep(testloop.POLL_SECONDS)


def require_wifi_joined(host):
    """Raises CheckFailed unless HOST's network came up on Wi-Fi in this start: the log since the start has to hold the
    line that says Wi-Fi joined the network of the Wi-Fi file (WIFI_JOINED_PATTERN), and the lines that say the Pi
    answers to its name and has its clock from NTP (wait_for_network_lines())."""
    wait_for_network_lines(host)
    log = testloop.log_since_start(host)
    if not WIFI_JOINED_PATTERN.search(log):
        raise CheckFailed("the log since the start has no line \"Wi-Fi started\"%s"
                          % (", only \"%s\"" % WIFI_SCAN_ONLY_MARK if WIFI_SCAN_ONLY_MARK in log else ""))


def scan_lines(log):
    """How many networks each Wi-Fi scan in LOG found, in the order of the scans (WIFI_SCAN_PATTERN)."""
    return [int(found) for found in WIFI_SCAN_PATTERN.findall(log)]


def scanned_networks(host):
    """Presses Scan in HOST's Network panel with the focus on Connection (keys_to_scan()) and returns how many networks
    the scan found, once the log since the start holds a scan's line more than before (scan_lines()), asking every
    testloop.POLL_SECONDS. Raises CheckFailed where none comes within WIFI_SCAN_WAIT_SECONDS, or where the scan found
    no network."""
    before = len(scan_lines(testloop.log_since_start(host)))
    press_typed(host, keys_to_scan())
    deadline = time.monotonic() + WIFI_SCAN_WAIT_SECONDS
    while True:
        scans = scan_lines(testloop.log_since_start(host))
        if len(scans) > before:
            if scans[-1] < 1:
                raise CheckFailed("the scan found no network")
            return scans[-1]
        if time.monotonic() >= deadline:
            raise CheckFailed("no scan's line came within %d s of Space on Scan" % WIFI_SCAN_WAIT_SECONDS)
        time.sleep(testloop.POLL_SECONDS)


def keep_picture(host, folder, name):
    """Keeps HOST's screen once it has settled (settled_screenshot()) as the file NAME in FOLDER."""
    testloop.save(os.path.join(folder, name), settled_screenshot(host, folder))


def wifi_restore_fault(text, wifi):
    """What is wrong with TEXT, the bytes of HOST's Wi-Fi file after restore_wifi() put it back (wifi_file()), where
    WIFI is the file the Pi had before, as a clause of a failure's message, or None where it is as it was: no file
    where WIFI is None, and the same bytes where it is not. The clause never shows the file, which holds the password."""
    if wifi is None:
        return None if text is None else "the Wi-Fi file is still on the card, which had none before"
    if text is None:
        return "the Wi-Fi file is not on the card, which had one before"
    return None if text == wifi else "the Wi-Fi file on the card is not the one it had before"


def restore_wifi(host, who, commit, settings, wifi):
    """Puts HOST's own settings file SETTINGS back, and its own Wi-Fi file WIFI, or removes the file where WIFI is None
    (REMOVE_WIFI_ROUTE), reads the Wi-Fi file back (wifi_restore_fault()), and starts the Pi again for WHO's lease into
    the kernel of COMMIT (restart_pi()), so it joins its own network again. Says so as a clause of a message. Raises
    what testloop.request() and restart_pi() raise, and CheckFailed, after the start, where the file read back is not as
    the Pi had it."""
    if wifi is None:
        testloop.request(host, REMOVE_WIFI_ROUTE, b"", "POST", repeatable=True)
    else:
        testloop.request(host, WIFI_ROUTE, wifi, "POST", repeatable=True)
    testloop.request(host, SETTINGS_ROUTE, settings, "POST", repeatable=True)
    fault = wifi_restore_fault(wifi_file(host), wifi)
    restart_pi(host, who, commit, False)
    if fault is not None:
        raise CheckFailed(fault)
    return "the Pi's own settings and Wi-Fi file are back and it started on them again"


def wifi_restored(host, who, commit, settings, wifi):
    """Puts HOST's own settings and Wi-Fi file back after a step of the wifi check that failed (restore_wifi()), and
    says how that went, as a clause of the failure's message. A Pi that no longer answers is off the network, as on a
    Wi-Fi it could not join, and the clause says how it comes back by hand."""
    try:
        return restore_wifi(host, who, commit, settings, wifi)
    except testloop.TestLoopError as failure:
        return ("the Pi's own settings and Wi-Fi file could not be put back: %s; where the Pi no longer answers, "
                "Connection Ethernet in its Control Board's Network panel, chosen at its own keyboard, brings it back"
                % failure)


def cut_short_mark():
    """The words the Pi's log line for an answer cut short holds after the request's line (CUT_MARK_CONSTANT in
    CUT_SOURCE_FILE, testloop.source_string()). Raises CheckFailed where the file defines none."""
    mark = testloop.source_string(CUT_SOURCE_FILE, CUT_MARK_CONSTANT)
    if mark is None:
        raise CheckFailed("%s does not define %s" % (CUT_SOURCE_FILE, CUT_MARK_CONSTANT))
    return mark


def whole_log(host):
    """HOST's older log followed by its current log (testloop.read_older_log(), testloop.read_log())."""
    return testloop.read_older_log(host) + testloop.read_log(host)


def cut_lines(log, mark):
    """The lines of LOG that say an answer was cut short, those that hold MARK (cut_short_mark()), in order."""
    return [line for line in log.splitlines() if mark in line]


def kept_answers(host, folder, mark, before):
    """Ends the record of HOST's answers (testloop.RECORDS) and keeps it in FOLDER as ANSWERS_FILE, followed by the
    lines of the Pi's whole log (whole_log()) that say an answer was cut short (cut_lines() with MARK) and are not among
    BEFORE, the set of those the log held as the check began. Says what the file holds and where, as a clause of a
    message. Where the Pi's log cannot be read, the file holds the record alone and the clause says so.

    The log is read after the record ends, over the network the Pi has then, so its own requests stay out of it."""
    record = testloop.RECORDS.pop(host)
    try:
        lines = [line for line in cut_lines(whole_log(host), mark) if line not in before]
        found = "%d line(s) of the Pi's log for an answer cut short" % len(lines)
    except testloop.TestLoopError as failure:
        lines, found = [], "the Pi's log could not be read: %s" % failure
    path = os.path.join(folder, ANSWERS_FILE)
    with open(path, "w", encoding="utf-8") as answers:
        answers.write(record.text())
        answers.write("\nThe lines of the Pi's log since the check began for an answer cut short:\n")
        answers.writelines(line + "\n" for line in lines)
    return "answers: %s, %s, in %s" % (record.summary(), found, path)


def check_wifi(host, who):
    """The Control Board's Network panel joins a Wi-Fi network, the one SECRETS_FILE names (read_wifi_network()), and keeps
    it after a start.

    HOST has to be the Pi's .local name (LOCAL_SUFFIX), as the Pi takes another address on Wi-Fi, and the NeXT has to
    run in NeXTSTEP with no dialog of Previous's and no menu showing (require_nextstep_without_menu()). The Pi's own
    settings and Wi-Fi file are kept in memory first, and the file's country (wifi_country()) is the one the Wi-Fi file
    has to hold afterwards. The menu is opened alone with its pointer in its corner (open_menu_with_pointer_home()), the
    Network panel opened (keys_to_network()) and its picture kept (ETHERNET_PICTURE_FILE); the keys then choose
    Connection Wi-Fi and type the network's name and password, with Country left as it is (keys_to_join()), and F12
    closes the menu. The Wi-Fi file has to hold the network, and the settings network=wifi
    (require_wifi_written()). The Pi is started again (restart_pi()), and its network has to come up on Wi-Fi
    (require_wifi_joined()). The panel is opened again and its picture kept (WIFI_PICTURE_FILE), and Scan has to find
    one network or more (scanned_networks()), whose picture is kept as well (SCANNED_PICTURE_FILE). The Pi's own settings and Wi-Fi file are put back, which is a removal of the file where the card had none, and the
    file is read back, which has to be gone or the same as before, and the Pi started again (restore_wifi()), also where a
    step failed (wifi_restored()), after the menu is closed (menu_closed()).

    From the first step to the restore, every attempt of a request to the Pi goes into a record with the timing of its
    head and of each piece of its answer (testloop.RECORDS), so the steps on Ethernet stand beside those on Wi-Fi. Once
    the Pi is back on its own network, the record goes into ANSWERS_FILE in the check's folder with the Pi's log lines
    for an answer cut short since the check began (kept_answers()), and the check's line names the file and sums it up,
    also where a step failed.

    The password is typed and compared, and never printed: no line, no failure and no record shows it, as the record
    keeps no query and no body. Raises CheckFailed where a step does not hold, before anything on the Pi changes where
    the host or the network does not do."""
    if not testloop.split_port(host)[0].endswith(LOCAL_SUFFIX):
        raise CheckFailed("the wifi check needs the Pi's %s name, as the Pi takes another address on Wi-Fi: %s"
                          % (LOCAL_SUFFIX, host))
    network = read_wifi_network()
    mark = cut_short_mark()
    require_nextstep_without_menu(host)
    commit = testloop.status(host).get("commit")
    settings = testloop.request(host, SETTINGS_ROUTE)
    original = wifi_file(host)
    wifi = {**network, "country": wifi_country(original)}
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % WIFI_STEP)
    cut_before = set(cut_lines(whole_log(host), mark))
    testloop.RECORDS[host] = testloop.AnswerRecord()
    try:
        open_menu_with_pointer_home(host)
        press_typed(host, keys_to_network())
        keep_picture(host, folder, ETHERNET_PICTURE_FILE)
        press_typed(host, keys_to_join(wifi))
        close_menu(host)
        require_wifi_written(host, wifi)
        note("%s starts on Wi-Fi" % host)
        restart_pi(host, who, commit, False)
        require_wifi_joined(host)
        require_nextstep_without_menu(host)
        open_menu_with_pointer_home(host)
        press_typed(host, keys_to_network())
        keep_picture(host, folder, WIFI_PICTURE_FILE)
        found = scanned_networks(host)
        keep_picture(host, folder, SCANNED_PICTURE_FILE)
        close_menu(host)
    except testloop.TestLoopError as failure:
        # The record is kept after the restore, which brings the Pi back on the network its log is read over.
        raise CheckFailed("%s; %s; %s; %s; pictures in %s"
                          % (failure, menu_closed(host), wifi_restored(host, who, commit, settings, original),
                             kept_answers(host, folder, mark, cut_before), folder)) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with its menu closed and its own network.
        menu_closed(host)
        wifi_restored(host, who, commit, settings, original)
        kept_answers(host, folder, mark, cut_before)
        raise
    note("the settings and Wi-Fi file of %s go back" % host)
    try:
        restored = restore_wifi(host, who, commit, settings, original)
    except testloop.TestLoopError as failure:
        raise CheckFailed("the Pi's own settings and Wi-Fi file could not be put back: %s; %s; pictures in %s"
                          % (failure, kept_answers(host, folder, mark, cut_before), folder)) from failure
    answers = kept_answers(host, folder, mark, cut_before)
    return ("the menu wrote the network into the Wi-Fi file and %s=%s, the Pi joined it at its start, and a scan found "
            "%d network(s); %s; %s; pictures of the Network panel in %s"
            % (NETWORK_SETTING, WIFI_NETWORK, found, restored, answers, folder))


# The admin-client check's name, which names the folder that keeps client_test.py's output (FOLDER_PREFIX_FORMAT).
CLIENT_STEP = "admin-client"
# The file in that folder that holds client_test.py's output, a line for each case and one for the requests.
CLIENT_OUTPUT_FILE = "client_test.txt"
# The test build's route that removes the admin's password file under every name a replacement leaves, with a session
# (kPathRemovePassword in interface/admin-test/test_routes.cpp).
REMOVE_PASSWORD_ROUTE = "/api/test/remove-password"
# The requests client_test.py sends after its cases (its --requests): `1000`, the count epic #6 asks of the admin.
CLIENT_REQUESTS = 1000
# How long client_test.py's cases and CLIENT_REQUESTS may take apart from its stop and its restart of the NeXT, in
# seconds: `300`, four times the 75 s they took on next4 on 2026-11-26.
CLIENT_OTHER_SECONDS = 300
# How long client_test.py may run, in seconds: `960`, CLIENT_OTHER_SECONDS and the longest a stop and a restart may
# each be answered in (client_test.KIOSK_JOB_SECONDS), so a run that ends past it hangs.
CLIENT_SECONDS = CLIENT_OTHER_SECONDS + 2 * client_test.KIOSK_JOB_SECONDS
# What begins each of client_test.py's lines that says how a case or the requests went: `ok  ` where it held and
# `FAIL` where it did not.
CLIENT_HELD_PREFIX = "ok  "
CLIENT_FAILED_PREFIX = "FAIL"
# How many of client_test.py's FAIL lines a failure quotes; the rest are in its output's file: `3`.
CLIENT_FAILURES_QUOTED = 3
# How long the admin refuses every sign-in from a source that guessed wrong too often, in seconds, counted from the
# first wrong guess: `300` (kWrongWindowSeconds in interface/admin-access/attempts.hpp). client_test.py ends with this
# Mac's source locked out for it.
LOCKOUT_SECONDS = 300
# How much longer than LOCKOUT_SECONDS the check waits for a sign-in, in seconds: `30`, for the time between the
# first wrong guess and the first ask.
LOCKOUT_SLACK_SECONDS = 30
# How often the check asks for a sign-in while the source is locked out, in seconds: `2`. The admin counts none of
# those asks (testloop.REASON_TOO_MANY_ATTEMPTS).
LOCKOUT_POLL_SECONDS = 2


def run_client_test(host, code, output):
    """Runs tests/admin/client_test.py against HOST's admin at the address it answers at (testloop.answering()), with
    the claim code CODE and with --operate, --requests CLIENT_REQUESTS and --interface, and writes what it prints into
    the file OUTPUT. It claims the Pi with client_test.PASSWORD, changes that to client_test.SECOND_PASSWORD, stops,
    starts and restarts the NeXT, and locks this Mac's source out for LOCKOUT_SECONDS.

    Returns its exit status, the number of its cases and requests that failed, at most 255. Raises CheckFailed where it
    runs longer than CLIENT_SECONDS."""
    command = [sys.executable, client_test.__file__, "--base", "http://" + testloop.answering(host),
               "--claim-code", code, "--operate", "--requests", str(CLIENT_REQUESTS), "--interface"]
    with open(output, "w", encoding="utf-8") as kept:
        try:
            return subprocess.run(command, stdout=kept, stderr=subprocess.STDOUT, timeout=CLIENT_SECONDS,
                                  check=False).returncode
        except subprocess.TimeoutExpired:
            raise CheckFailed("client_test.py ran longer than %d s against %s; its output is in %s"
                              % (CLIENT_SECONDS, host, output)) from None


def client_lines(output, prefix):
    """The lines of client_test.py's output in the file OUTPUT that begin with PREFIX, CLIENT_HELD_PREFIX or
    CLIENT_FAILED_PREFIX, in their order and without their end."""
    with open(output, encoding="utf-8") as kept:
        return [line.rstrip("\n") for line in kept if line.startswith(prefix)]


def sign_in_with_one_of(host, passwords):
    """Signs in to HOST with the first of PASSWORDS the admin takes, trying them in their order, and returns the
    password and its session as a Cookie header (testloop.sign_in()). While the admin locks this Mac's source out
    (testloop.REASON_TOO_MANY_ATTEMPTS) the same password is asked again every LOCKOUT_POLL_SECONDS, up to
    LOCKOUT_SECONDS and LOCKOUT_SLACK_SECONDS from the call. A password the admin refuses counts as a wrong guess, so
    PASSWORDS holds no more than the admin allows a source.

    Raises CheckFailed where the admin takes none of PASSWORDS, which it names by their place only, and
    testloop.Refused where it still locks the source out at the deadline or refuses for another reason."""
    deadline = time.monotonic() + LOCKOUT_SECONDS + LOCKOUT_SLACK_SECONDS
    for password in passwords:
        while True:
            try:
                return password, testloop.sign_in(host, password)
            except testloop.Refused as refused:
                if refused.reason == testloop.REASON_PASSWORD_REFUSED:
                    break
                if refused.reason != testloop.REASON_TOO_MANY_ATTEMPTS or time.monotonic() >= deadline:
                    raise
                time.sleep(LOCKOUT_POLL_SECONDS)
    raise CheckFailed("the admin of %s takes none of the %d passwords it may have" % (host, len(passwords)))


def shared_password_given_back(host, who):
    """Gives HOST's admin the shared test password again (testloop.admin_password()) after the admin-client check, and
    says how, as a clause of the check's line. A Pi without a password is claimed with it (testloop.claim()). A Pi
    with one is signed in to with the shared password, client_test.SECOND_PASSWORD or client_test.PASSWORD, whichever
    it takes (sign_in_with_one_of(), under WHO's lease while the lockout lasts), and given the shared one where it had
    another. Either way the shared password then has to sign in, and its session is kept (testloop.SESSIONS).

    Raises what testloop.claim(), sign_in_with_one_of() and testloop.choose_password() raise, and testloop.Refused
    where the shared password does not sign in at the end."""
    testloop.SESSIONS.pop(host, None)
    testloop.PASSWORDS.pop(host, None)
    shared = testloop.admin_password()
    if not testloop.claimed(host):
        testloop.claim(host)
        return "the shared password claimed %s again" % host
    started = time.monotonic()
    with lease_kept(host, who):
        password, cookie = sign_in_with_one_of(host, (shared, client_test.SECOND_PASSWORD, client_test.PASSWORD))
    waited = time.monotonic() - started
    if password != shared:
        testloop.choose_password(host, cookie, shared)
    testloop.SESSIONS[host] = testloop.sign_in(host, shared)
    return "the shared password signs in to %s again, %d s after client_test.py ended" % (host, waited)


def shared_password_restored(host, who):
    """Gives HOST's admin the shared test password again after a step of the admin-client check that failed
    (shared_password_given_back()), and says how that went, as a clause of the failure's message."""
    try:
        return shared_password_given_back(host, who)
    except testloop.TestLoopError as failure:
        return "the shared password did not go back onto %s: %s" % (host, failure)


def check_admin_client(host, who):
    """tests/admin/client_test.py run against HOST's admin as a browser would call it, with --operate, --requests
    CLIENT_REQUESTS and --interface (run_client_test()), under WHO's lease.

    client_test.py needs a Pi without a password and the claim code its screen shows. The Pi is started again first
    (restart_pi()), so the code of that start is not spent: the Pi had its password then, and only a claim spends one.
    The test build then removes the password file (REMOVE_PASSWORD_ROUTE). The admin reads the file at each request, so
    the Pi has no password from that moment, and the code is read from it (testloop.claim_code()). No session is needed
    after the removal until the shared password is back, so the check never signs in to a Pi without a password, which
    the admin would count as a wrong guess.

    Then the shared test password is given back (shared_password_given_back()), and the NeXT, which client_test.py
    restarted, has to show its Workspace (wait_for_workspace()). Where a step from the removal on failed, the shared
    password is given back before the failure is raised, which says how that went (shared_password_restored()); an
    error of any other kind is raised as it is once that is done. client_test.py's output is kept in a folder of its
    own (FOLDER_PREFIX_FORMAT, CLIENT_STEP), which is deleted where every case and request held.

    Raises CheckFailed where a step from the removal on failed or a case or a request of client_test.py failed, which
    quotes the first CLIENT_FAILURES_QUOTED of its FAIL lines and names the file, and what restart_pi(),
    shared_password_given_back() and wait_for_workspace() raise."""
    commit = testloop.status(host).get("commit")
    restart_pi(host, who, commit, False)
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % CLIENT_STEP)
    output = os.path.join(folder, CLIENT_OUTPUT_FILE)
    try:
        note("the admin password of %s is removed" % host)
        testloop.request(host, REMOVE_PASSWORD_ROUTE, b"", "POST")
        code = testloop.claim_code(host)
        note("client_test.py runs against %s" % host)
        started = time.monotonic()
        with lease_kept(host, who):
            failures = run_client_test(host, code, output)
        took_seconds = time.monotonic() - started
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s" % (failure, shared_password_restored(host, who))) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with the shared password.
        shared_password_restored(host, who)
        raise
    note("the shared password goes back onto %s" % host)
    given_back = shared_password_given_back(host, who)
    wait_for_workspace(host, who)
    if failures:
        quoted = "; ".join(client_lines(output, CLIENT_FAILED_PREFIX)[:CLIENT_FAILURES_QUOTED])
        raise CheckFailed("client_test.py counted %d failure(s): %s; its output is in %s; %s"
                          % (failures, quoted, output, given_back))
    held = len(client_lines(output, CLIENT_HELD_PREFIX))
    shutil.rmtree(folder)
    return "client_test.py held %d lines, its cases and %d requests, in %d s; %s" % (
        held, CLIENT_REQUESTS, took_seconds, given_back)


def keys_to_utcp():
    """The keys, as USB HID usages in the order they are pressed, that give the focus to the Administration panel's
    switch UTCP from the Control Board shown alone with no entry lit: the Downs to its entry Administration...
    (testloop.downs_to(), testloop.ENTRY_ADMINISTRATION), Return, which opens the panel with the focus on its first
    control (MenuInput::OpenLit() in interface/f12/menu_input.cpp), and testloop.TABS_TO_UTCP Tabs."""
    return ([testloop.USAGE_DOWN] * testloop.downs_to(testloop.ENTRY_ADMINISTRATION) + [testloop.USAGE_RETURN]
            + [testloop.USAGE_TAB] * testloop.TABS_TO_UTCP)


def utcp_open(host):
    """Whether HOST's UTCP routes answer: True where the structured state (testloop.system_state()) answers, False
    where the admin refuses it with UTCP_UNAVAILABLE_REASON, as it does while the `utcp` setting is off (UtcpAdmits() in
    interface/admin-utcp/json_response.hpp). Raises what testloop.system_state() raises for any other refusal or no
    answer."""
    try:
        testloop.system_state(host)
    except testloop.Refused as refused:
        if refused.reason != UTCP_UNAVAILABLE_REASON:
            raise
        return False
    return True


def wait_for_utcp(host, wanted):
    """Waits until HOST's UTCP routes answer, where WANTED, or refuse with UTCP_UNAVAILABLE_REASON, where not
    (utcp_open()), asking every testloop.STATUS_POLL_SECONDS. Raises CheckFailed after MENU_WAIT_SECONDS, as the
    switch turns with the key the menu takes."""
    deadline = time.monotonic() + MENU_WAIT_SECONDS
    while utcp_open(host) != wanted:
        if time.monotonic() >= deadline:
            raise CheckFailed("the UTCP routes %s within %d s"
                              % ("did not answer again" if wanted else "still answered", MENU_WAIT_SECONDS))
        time.sleep(testloop.STATUS_POLL_SECONDS)


def utcp_recovered(host):
    """Turns UTCP on again on HOST after a step of the utcp check that failed, where its routes refuse and the F12
    menu shows with the focus still on the switch, closes the menu where it shows (testloop.close_f12_menu(), which
    looks at the screen, as the structured state may refuse), and says how that went, as a clause of the failure's
    message."""
    try:
        if not utcp_open(host):
            if not testloop.shows(host, "f12_menu"):
                return "UTCP is off and the Control Board does not show"
            testloop.key(host, testloop.USAGE_SPACE)
            wait_for_utcp(host, True)
        testloop.close_f12_menu(host)
    except testloop.TestLoopError as failure:
        return "UTCP could not be turned on again: %s" % failure
    return "UTCP is on and the Control Board closed"


def check_utcp(host, who):
    """The Control Board's Administration panel's switch UTCP, turned off and on again while the menu shows: with it off
    the structured state has to be refused with UTCP_UNAVAILABLE_REASON and the setup (SETUP_ROUTE), which reads the
    card's root without the emulator's settings, has to answer; with it on again the structured state has to answer.
    The switch takes effect at once, so the Pi is not started again. The menu writes the settings file as it closes,
    so the Pi's own file is then put back over HTTP, also where a step failed; where one failed, the Pi is also
    started again (restart_pi()), as the kernel writes its settings from memory and a key that went elsewhere may have
    changed another setting there. The check needs UTCP on at its start.

    Raises CheckFailed where the routes do not refuse with the switch off, the setup does not answer then, or the
    routes do not answer again with it on, and what restart_pi() raises. Raises CheckFailed before any key where the
    NeXT does not run in NeXTSTEP without the menu (require_nextstep_without_menu())."""
    commit = testloop.status(host).get("commit")
    original = testloop.request(host, SETTINGS_ROUTE)
    require_nextstep_without_menu(host)
    held = False
    try:
        open_menu_alone(host)
        try:
            press_keys(host, keys_to_utcp() + [testloop.USAGE_SPACE])
            wait_for_utcp(host, False)
            systems = len(setup_state(host)[SYSTEMS_MEMBER])
            testloop.key(host, testloop.USAGE_SPACE)
            wait_for_utcp(host, True)
            close_menu(host)
        except testloop.TestLoopError as failure:
            raise CheckFailed("%s; %s" % (failure, utcp_recovered(host))) from failure
        held = True
    finally:
        note("the settings file of %s goes back" % host)
        testloop.request(host, SETTINGS_ROUTE, original, "POST", repeatable=True)
        if not held:
            restart_pi(host, who, commit, False)
    return ("the UTCP routes refused with UTCP off, the setup answered then with %d system(s), and the routes "
            "answered again with UTCP on" % systems)


def ethernet_connected(text):
    """Whether TEXT, the bytes of previous.cfg, has the NeXT's Ethernet connected: True where its one switch line
    (ETHERNET_LINE) says ETHERNET_ON in any case, as Previous reads it, and False for any other value. Raises CheckFailed
    where TEXT has no such line or more than one, as the check could then not turn it."""
    values = ETHERNET_LINE.findall(text)
    if len(values) != 1:
        raise CheckFailed("previous.cfg has %d lines %s rather than one" % (len(values), ETHERNET_KEY))
    return values[0][1].decode("ascii").upper() == ETHERNET_ON


def with_ethernet(text, connected):
    """TEXT, the bytes of previous.cfg with one switch line (ethernet_connected()), with that line saying ETHERNET_ON
    where CONNECTED and ETHERNET_OFF where not, and every other byte as it stood."""
    ethernet_connected(text)
    value = (ETHERNET_ON if connected else ETHERNET_OFF).encode("ascii")
    return ETHERNET_LINE.sub(lambda line: line.group(1) + value, text, count=1)


def terminal_offered(host):
    """What HOST's status says of the Terminal (TERMINAL_CAPABILITY in CAPABILITIES_MEMBER): True or False, and None
    where it says nothing."""
    return testloop.status(host).get(CAPABILITIES_MEMBER, {}).get(TERMINAL_CAPABILITY)


def terminal_opened(host, origin=None, cookie=None):
    """A Terminal on HOST's admin (terminal_client.open_session()) with the session COOKIE, a Cookie header, the
    lease's session (testloop.session()) where None, and ORIGIN, the admin's own page where None, within
    TERMINAL_OPEN_SECONDS. Raises what open_session() raises."""
    address, port = testloop.answering_address(host)
    page = origin or "http://" + testloop.answering(host)
    return terminal_client.open_session(address, port, cookie or testloop.session(host), page, TERMINAL_OPEN_SECONDS)


def terminal_refusal(host, origin=None):
    """The reason HOST's admin refuses a Terminal opened from ORIGIN with (terminal_opened()); None where it accepts
    one, which is then closed at once."""
    try:
        terminal_opened(host, origin).close()
    except testloop.Refused as refused:
        return refused.reason
    return None


def refusal_text(reason):
    """REASON, what terminal_refusal() returned, as a check's message names it: `accepted` for None, else `refused with`
    and the reason."""
    return "accepted" if reason is None else "refused with %s" % reason


def wait_for_log_count(host, line, count, seconds):
    """Waits until the log of HOST since its start (testloop.log_since_start()) holds LINE more than COUNT times, asking
    every testloop.STATUS_POLL_SECONDS. Raises CheckFailed after SECONDS."""
    deadline = time.monotonic() + seconds
    while testloop.log_since_start(host).count(line) <= count:
        if time.monotonic() >= deadline:
            raise CheckFailed("the log logged no new %r within %d s" % (line, seconds))
        time.sleep(testloop.STATUS_POLL_SECONDS)


def no_terminal(host):
    """Checks that HOST's admin, with the NeXT's Ethernet off and so no SLiRP, offers no Terminal: its status says
    False, and a Terminal from its own page is refused with REASON_NOT_FOUND. Returns a clause saying so, and raises
    CheckFailed where either does not hold."""
    offered = terminal_offered(host)
    if offered is not False:
        raise CheckFailed("without Ethernet the status says %s %r rather than False" % (TERMINAL_CAPABILITY, offered))
    reason = terminal_refusal(host)
    if reason != REASON_NOT_FOUND:
        raise CheckFailed("without Ethernet a Terminal was %s rather than refused with %s"
                          % (refusal_text(reason), REASON_NOT_FOUND))
    return "without Ethernet the admin offered no Terminal and refused one with %s" % REASON_NOT_FOUND


def terminal_held(host):
    """Checks HOST's Terminal with the NeXT's Ethernet on, so SLiRP runs. The status has to say True, and a Terminal from
    FOREIGN_ORIGIN has to be refused with REASON_ANOTHER_ORIGIN. One from the admin's own page signs in as
    TERMINAL_LOGIN at TERMINAL_ROWS by TERMINAL_COLUMNS and has to reach csh's prompt (TERMINAL_PROMPT_END) within
    TERMINAL_LOGIN_SECONDS. While it is open, a second one has to be refused with REASON_TOO_MANY_STREAMS. The shell has
    to run TERMINAL_ECHO_COMMAND with a random token, `stty size` has to report the size, and again after a resize to
    TERMINAL_RESIZED_ROWS by TERMINAL_RESIZED_COLUMNS. `logout` has to close the Terminal with TERMINAL_CLOSE_GOING_AWAY,
    and the admin has to log TERMINAL_ENDED_LINE once more than before. The session is closed from this side in any case.
    Returns a clause saying what held, and raises CheckFailed or terminal_client.TerminalFault where a step does not."""
    offered = terminal_offered(host)
    if offered is not True:
        raise CheckFailed("with Ethernet the status says %s %r rather than True" % (TERMINAL_CAPABILITY, offered))
    reason = terminal_refusal(host, FOREIGN_ORIGIN)
    if reason != REASON_ANOTHER_ORIGIN:
        raise CheckFailed("a Terminal from %s was %s rather than refused with %s"
                          % (FOREIGN_ORIGIN, refusal_text(reason), REASON_ANOTHER_ORIGIN))
    ended = TERMINAL_ENDED_LINE % TERMINAL_CLOSE_GOING_AWAY
    session = terminal_opened(host)
    try:
        session.greet(TERMINAL_LOGIN, TERMINAL_ROWS, TERMINAL_COLUMNS)
        session.wait_for(TERMINAL_PROMPT_END, TERMINAL_LOGIN_SECONDS)
        reason = terminal_refusal(host)
        if reason != REASON_TOO_MANY_STREAMS:
            raise CheckFailed("a second Terminal was %s rather than refused with %s"
                              % (refusal_text(reason), REASON_TOO_MANY_STREAMS))
        token = secrets.token_hex(TERMINAL_TOKEN_BYTES).encode("ascii")
        session.keys(TERMINAL_ECHO_COMMAND % token)
        session.wait_for(TERMINAL_ECHO_ANSWER % token, TERMINAL_ANSWER_SECONDS)
        session.keys(TERMINAL_SIZE_COMMAND)
        session.wait_for(TERMINAL_SIZE_ANSWER % (TERMINAL_ROWS, TERMINAL_COLUMNS), TERMINAL_ANSWER_SECONDS)
        session.resize(TERMINAL_RESIZED_ROWS, TERMINAL_RESIZED_COLUMNS)
        session.keys(TERMINAL_SIZE_COMMAND)
        session.wait_for(TERMINAL_SIZE_ANSWER % (TERMINAL_RESIZED_ROWS, TERMINAL_RESIZED_COLUMNS),
                         TERMINAL_ANSWER_SECONDS)
        logged = testloop.log_since_start(host).count(ended)
        session.keys(TERMINAL_LOGOUT)
        code = session.wait_for_close(TERMINAL_CLOSE_SECONDS)
    finally:
        session.close()
    if code != TERMINAL_CLOSE_GOING_AWAY:
        raise CheckFailed("logout closed the Terminal with %d rather than %d" % (code, TERMINAL_CLOSE_GOING_AWAY))
    wait_for_log_count(host, ended, logged, TERMINAL_LOG_SECONDS)
    return ("with Ethernet the admin refused another page's Terminal and a second one, signed in as %s, ran a command, "
            "reported %dx%d and %dx%d after the resize, and closed with %d on logout"
            % (TERMINAL_LOGIN, TERMINAL_ROWS, TERMINAL_COLUMNS, TERMINAL_RESIZED_ROWS, TERMINAL_RESIZED_COLUMNS,
               TERMINAL_CLOSE_GOING_AWAY))


def terminal_signed_out(host):
    """Checks that a sign-out ends the Terminal its session opened. A session of its own (testloop.another_session()),
    so that the lease's stays signed in, opens a Terminal that signs in as TERMINAL_LOGIN up to csh's prompt
    (TERMINAL_PROMPT_END). Once the admin has answered that session's sign-out (testloop.sign_out()), the Terminal has
    to close with TERMINAL_CLOSE_POLICY within TERMINAL_SIGN_OUT_SECONDS. The session is closed from this side in any
    case. Returns a clause saying how long the close took, and raises CheckFailed or terminal_client.TerminalFault
    where a step does not hold."""
    cookie = testloop.another_session(host)
    session = terminal_opened(host, cookie=cookie)
    try:
        session.greet(TERMINAL_LOGIN, TERMINAL_ROWS, TERMINAL_COLUMNS)
        session.wait_for(TERMINAL_PROMPT_END, TERMINAL_LOGIN_SECONDS)
        testloop.sign_out(host, cookie)
        signed_out = time.monotonic()
        try:
            code = session.wait_for_close(TERMINAL_SIGN_OUT_SECONDS)
        except testloop.NoAnswer as failure:
            raise CheckFailed("the Terminal stayed open for %d s after its session signed out (%s)"
                              % (TERMINAL_SIGN_OUT_SECONDS, failure)) from failure
        took = time.monotonic() - signed_out
    finally:
        session.close()
    if code != TERMINAL_CLOSE_POLICY:
        raise CheckFailed("signing out closed the Terminal with %d rather than %d" % (code, TERMINAL_CLOSE_POLICY))
    return "signing out closed its Terminal with %d after %.2f s" % (TERMINAL_CLOSE_POLICY, took)


def terminal_state(host, connected):
    """Checks HOST's Terminal as previous.cfg's Ethernet switch, CONNECTED, makes it: terminal_held() and then
    terminal_signed_out() where on, no_terminal() where off. Returns their clauses."""
    if not connected:
        return no_terminal(host)
    return "%s; %s" % (terminal_held(host), terminal_signed_out(host))


def config_started(host, who, commit, config):
    """Starts HOST with CONFIG, the bytes of previous.cfg, for WHO's lease. NeXTSTEP is shut down from its Power panel
    where the Workspace shows (power_off()), since the emulator reads previous.cfg only at the Pi's start. CONFIG is then
    written (EMULATOR_CONFIG_ROUTE), and the Pi restarted into COMMIT (testloop.restart()) until the Workspace shows
    (wait_for_workspace())."""
    if workspace_shown(testloop.system_state(host)):
        power_off(host, who)
    testloop.request(host, EMULATOR_CONFIG_ROUTE, config, "POST", repeatable=True)
    extend_lease(host, who)
    testloop.restart(host, commit)
    wait_for_workspace(host, who)


def check_terminal(host, who):
    """The admin's Terminal, a Telnet session to the NeXT over SLiRP (GET terminal_client.TERMINAL_PATH), checked with
    the NeXT's Ethernet as previous.cfg has it and then with the switch turned the other way (with_ethernet()). With it
    on, the Terminal has to sign in and work (terminal_held()) and end with its session's sign-out
    (terminal_signed_out()); with it off, the admin must offer none (no_terminal()).
    previous.cfg is put back afterwards and the Pi started with it (config_started()), also where a step failed, and
    read back. The NeXT has to show its Workspace at the start.

    Raises CheckFailed where a step does not hold or previous.cfg reads back otherwise, and what the steps raise."""
    commit = testloop.status(host).get("commit")
    wait_for_workspace(host, who)
    original = testloop.request(host, EMULATOR_CONFIG_ROUTE)
    connected = ethernet_connected(original)
    clauses = [terminal_state(host, connected)]
    try:
        config_started(host, who, commit, with_ethernet(original, not connected))
        clauses.append(terminal_state(host, not connected))
    finally:
        note("previous.cfg of %s goes back" % host)
        config_started(host, who, commit, original)
        if testloop.request(host, EMULATOR_CONFIG_ROUTE) != original:
            raise CheckFailed("previous.cfg reads back otherwise than before the check")
    return "; ".join(clauses)


def boost_value(text):
    """The value of the one boost line (BOOST_LINE) in TEXT, the bytes of config.txt as text: SETTING_ON or
    SETTING_OFF. Raises CheckFailed where TEXT has none or more than one, as the switch then turns nothing."""
    values = BOOST_LINE.findall(text)
    if len(values) != 1:
        raise CheckFailed("config.txt has %d boost lines rather than one" % len(values))
    return values[0]


def with_boost(text, value):
    """TEXT, config.txt as text with one boost line (boost_value()), with that line saying VALUE, SETTING_ON or
    SETTING_OFF, and every other line as it stood, as the switch turns the line in place."""
    return BOOST_LINE.sub(BOOST_LINE_FORMAT % value, text, count=1)


def cpu_clock(host):
    """The ARM's clock on HOST as the kernel logged it at the Pi's start (CPU_CLOCK_LINE in testloop.log_since_start()),
    a Clock. Raises CheckFailed where the log since the start holds no such line."""
    found = CPU_CLOCK_LINE.findall(testloop.log_since_start(host))
    if not found:
        raise CheckFailed("the log since the start names no CPU clock")
    return Clock(*(int(megahertz) for megahertz in found[-1]))


def clock_text(clock):
    """CLOCK, a Clock, as the check's line names it: `1800 MHz (600 to 1800 MHz)`."""
    return "%d MHz (%d to %d MHz)" % clock


def turn_arm_boost(host):
    """Turns the Machine panel's switch ARM at 1800 MHz on HOST and closes the Control Board, which writes config.txt's boost
    line (WriteArmBoost() in interface/f12/front/menu_front.cpp).

    The NeXT has to run in NeXTSTEP with no dialog of Previous's and no menu showing (require_nextstep_without_menu()).
    The menu is opened alone (open_menu_alone()), the keys to its entry Machine... (testloop.keys_to_open(),
    testloop.ENTRY_MACHINE) open the panel with the focus on its first control, Shift-Tab takes the focus
    back to its last one, which is the switch, as Tab wraps at either end and the switch ends the panel's last group
    (kRunning in interface/f12/menu_structure.cpp), and Space turns it. F12 closes the menu (close_menu())."""
    require_nextstep_without_menu(host)
    open_menu_alone(host)
    press_keys(host, testloop.keys_to_open(testloop.ENTRY_MACHINE) + [SHIFT_TAB, testloop.USAGE_SPACE])
    close_menu(host)


def firmware_config_restored(host, original):
    """Closes the Control Board on HOST where it shows (menu_closed()) and puts ORIGINAL, its config.txt from before the
    arm-boost check, back where the card holds another (testloop.replace_firmware_config()), after a step of the check
    that failed, and says how both went, as a clause of the failure's message."""
    closed = menu_closed(host)
    try:
        if testloop.firmware_config(host) == original:
            return "%s; config.txt is as it was" % closed
        testloop.replace_firmware_config(host, original)
    except testloop.TestLoopError as failure:
        return "%s; config.txt could not be put back: %s" % (closed, failure)
    return "%s; config.txt was put back, which the Pi takes at its next start" % closed


def check_arm_boost(host, who):
    """The Machine panel's switch ARM at 1800 MHz turns config.txt's boost line, and the ARM runs slower with it off.

    The check waits for the Workspace first (wait_for_workspace()), config.txt has to say arm_boost=1 (boost_value()),
    and the clock the kernel logged at the Pi's start is read
    (cpu_clock()). The switch is turned off (turn_arm_boost()), config.txt then has to be the same with arm_boost=0
    (with_boost()), and the Pi is started again (restart_pi()) and its clock read. Then the switch is turned on, config.txt
    has to be as it was, and the Pi is started again. The ARM's highest clock with arm_boost=0 has to lie below the one
    with arm_boost=1. The line names the three clocks.

    Where a step fails, the menu is closed and the original config.txt put back (firmware_config_restored()) before
    the failure is raised, and run_check() brings the NeXT back to its Workspace. An error of any other kind is raised
    as it is once both are done."""
    # A Pi that has just started runs the NeXT before NeXTSTEP shows its Workspace, and the start after the switch
    # shuts NeXTSTEP down from there (power_off()), so nothing changes before the Workspace shows.
    wait_for_workspace(host, who)
    commit = testloop.status(host).get("commit")
    original = testloop.firmware_config(host)
    if boost_value(original) != SETTING_ON:
        raise CheckFailed("config.txt says %s; nothing changed" % (BOOST_LINE_FORMAT % SETTING_OFF))
    before = cpu_clock(host)
    clocks = {}
    try:
        for value in (SETTING_OFF, SETTING_ON):
            note("ARM at 1800 MHz turned to %s on %s" % (BOOST_LINE_FORMAT % value, host))
            turn_arm_boost(host)
            if testloop.firmware_config(host) != with_boost(original, value):
                raise CheckFailed("config.txt is not the one from before with %s after the switch"
                                  % (BOOST_LINE_FORMAT % value))
            restart_pi(host, who, commit, False)
            clocks[value] = cpu_clock(host)
    except testloop.TestLoopError as failure:
        raise CheckFailed("%s; %s" % (failure, firmware_config_restored(host, original))) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with its menu closed and its own config.txt.
        firmware_config_restored(host, original)
        raise
    text = "before: %s; with %s: %s; with %s: %s" % (
        clock_text(before), BOOST_LINE_FORMAT % SETTING_OFF, clock_text(clocks[SETTING_OFF]),
        BOOST_LINE_FORMAT % SETTING_ON, clock_text(clocks[SETTING_ON]))
    if clocks[SETTING_OFF].highest >= clocks[SETTING_ON].highest:
        raise CheckFailed("the ARM runs no slower with %s: %s" % (BOOST_LINE_FORMAT % SETTING_OFF, text))
    return text


def with_fixed_speed(text):
    """TEXT, the bytes of previous.cfg, with Variable Speed's one line (VARIABLE_SPEED_LINE) saying CONFIG_FALSE, which
    enables the Machine panel's CPU Clock slider (Enabled::FixedSpeed in interface/f12/menu_structure.hpp), and every
    other byte as it stood. Raises CheckFailed where TEXT has no such line or more than one."""
    found = VARIABLE_SPEED_LINE.findall(text)
    if len(found) != 1:
        raise CheckFailed("previous.cfg has %d lines %s rather than one" % (len(found), VARIABLE_SPEED[1]))
    return VARIABLE_SPEED_LINE.sub(lambda line: line.group(1) + CONFIG_FALSE.encode("ascii"), text, count=1)


def cpu_clock_keys(arrow):
    """The keys that open the Machine panel (testloop.keys_to_open(), testloop.ENTRY_MACHINE) and take its CPU Clock
    slider to the end ARROW leads to, testloop.USAGE_DOWN for its highest step and testloop.USAGE_UP for Original.

    The panel opens with the focus on its first control, and Shift-Tab takes it back to its last. That is the switch
    ARM at 1800 MHz on a board that boosts and the slider on any other, as the slider comes before the switch (kRunning
    in interface/f12/menu_structure.cpp). So Shift-Tab and CPU_CLOCK_ARROWS of ARROW come twice: one of the two lands on
    the slider, and the other on the ARM's switch or on Variable Speed, a switch, which an arrow does not turn
    (MenuInput::ControlKey() in interface/f12/menu_input.cpp)."""
    stepped = [SHIFT_TAB] + [arrow] * CPU_CLOCK_ARROWS
    return testloop.keys_to_open(testloop.ENTRY_MACHINE) + stepped + stepped


def next_starts(state):
    """How often STATE, the structured state or a state event's, says the NeXT started (testloop.STARTS_MEMBER)."""
    return state.get(testloop.PREVIOUS_MEMBER, {}).get(testloop.STARTS_MEMBER)


def m68k_megahertz(host):
    """The clock HOST's m68k runs at in MHz, as the latest speed reading of its structured state gives it
    (SPEED_MEMBER, M68K_MEMBER, MEGAHERTZ_MEMBER). Raises CheckFailed where the state has no reading yet."""
    reading = testloop.system_state(host).get(SPEED_MEMBER) or {}
    megahertz = reading.get(M68K_MEMBER, {}).get(MEGAHERTZ_MEMBER)
    if megahertz is None:
        raise CheckFailed("the state gives no clock of the m68k")
    return megahertz


def step_cpu_clock(host, who, arrow, before):
    """Takes the Machine panel's CPU Clock slider on HOST to the end ARROW leads to with the keyboard alone
    (cpu_clock_keys()) and closes the Control Board, which saves previous.cfg. BEFORE is the file's CPU_CLOCK from before.

    The NeXT has to run in NeXTSTEP with no dialog of Previous's and no menu showing (require_nextstep_without_menu()).
    Where the file's CPU_CLOCK changes (settled_file()), Previous starts the NeXT again for it (Effect::RestartsNext in
    interface/f12/menu_structure.hpp), and the step waits for WHO's lease until the NeXT has started once more and shows
    its Workspace (wait_on_state_stream()). Returns the file's CPU_CLOCK after and the clock the m68k runs at
    (m68k_megahertz()), both as text, and whether the NeXT started again."""
    require_nextstep_without_menu(host)
    starts = next_starts(testloop.system_state(host))
    open_menu_alone(host)
    press_keys(host, cpu_clock_keys(arrow))
    close_menu(host)
    text = settled_file(host, EMULATOR_CONFIG_ROUTE, lambda saved: file_values(saved).get(CPU_CLOCK) != before)
    if text is None:
        return before, str(m68k_megahertz(host)), False
    wait_on_state_stream(host, who, lambda state: next_starts(state) != starts and workspace_shown(state),
                         START_WAIT_SECONDS, "the NeXT did not start again with its Workspace shown")
    return file_values(text).get(CPU_CLOCK), str(m68k_megahertz(host)), True


def check_cpu_clock(host, who):
    """The Machine panel's CPU Clock slider sets the clock the NeXT's CPU runs at, and Original its own.

    The check waits for the Workspace (wait_for_workspace()) and keeps previous.cfg. Where Variable Speed is on there,
    the Pi is started with it off first (with_fixed_speed(), config_started()), as only then the slider is enabled. The
    slider is taken to Original (step_cpu_clock()), which starts the NeXT again only where the file held another step,
    then to its highest step, and then back to Original. At Original, the file's CPU_CLOCK and the m68k's clock have to
    be the same; at the highest step, both have to be the same and above it. The line names the three. previous.cfg is
    then put back where it differs and the Pi started with it (config_started()), also where a step failed, and it has
    to read back byte for byte. Raises CheckFailed where a step does not hold, and what the steps raise."""
    wait_for_workspace(host, who)
    commit = testloop.status(host).get("commit")
    original = testloop.request(host, EMULATOR_CONFIG_ROUTE)
    fixed = with_fixed_speed(original)
    try:
        if fixed != original:
            note("Variable Speed switched off in previous.cfg of %s" % host)
            config_started(host, who, commit, fixed)
        clocks = []
        clock = file_values(fixed).get(CPU_CLOCK)
        for arrow in (testloop.USAGE_UP, testloop.USAGE_DOWN, testloop.USAGE_UP):
            clock, m68k, started = step_cpu_clock(host, who, arrow, clock)
            clocks.append((clock, m68k, started))
    finally:
        if testloop.request(host, EMULATOR_CONFIG_ROUTE) != original:
            note("previous.cfg of %s goes back" % host)
            config_started(host, who, commit, original)
        if testloop.request(host, EMULATOR_CONFIG_ROUTE) != original:
            raise CheckFailed("previous.cfg reads back otherwise than before the check")
    (own, own_m68k, _), (top, top_m68k, top_started), (back, back_m68k, back_started) = clocks
    text = "Original: nCpuFreq %s, m68k %s MHz; highest step: nCpuFreq %s, m68k %s MHz; back at Original: nCpuFreq " \
           "%s, m68k %s MHz; previous.cfg put back" % (own, own_m68k, top, top_m68k, back, back_m68k)
    if own != own_m68k or back != own or back_m68k != own:
        raise CheckFailed("Original does not run the m68k at its own clock: %s" % text)
    if not top_started or not back_started or top != top_m68k or int(top) <= int(own):
        raise CheckFailed("the highest step does not run the m68k faster than Original: %s" % text)
    return text


def software_listing(host):
    """HOST's software catalog as GET SOFTWARE_ROUTE answers it, a dict: the entries, the shipped entries removed, the
    download running or last run, and the room left for images."""
    return json.loads(testloop.request(host, SOFTWARE_ROUTE))


def post_json(host, path, body, answer_seconds=None, timeout=None):
    """Posts BODY, a dict, as JSON to the route PATH on HOST once, and returns the answer as a dict. Raises
    testloop.Refused where the admin refuses it, with the reason it names."""
    return json.loads(testloop.request(host, path, json.dumps(body).encode("utf-8"), "POST", timeout=timeout,
                                       answer_seconds=answer_seconds))


def catalog_of(listing):
    """What LISTING, an answer of SOFTWARE_ROUTE, says the catalog holds, for comparing the catalog before and after the
    check: each entry by its identifier without DOWNLOADED_MEMBER, which tells the Discs folder rather than the catalog,
    and the identifiers of the shipped entries removed, in their order."""
    entries = {entry[IDENTIFIER_MEMBER]: {key: value for key, value in entry.items() if key != DOWNLOADED_MEMBER}
               for entry in listing[ENTRIES_MEMBER]}
    return entries, [entry[IDENTIFIER_MEMBER] for entry in listing[REMOVED_MEMBER]]


def catalog_difference(before, after):
    """What differs between two catalogs of catalog_of(), BEFORE and AFTER, as a clause: the identifiers of the entries
    that came, went or changed, and the removed entries where they differ; empty where the two are the same."""
    entries_before, removed_before = before
    entries_after, removed_after = after
    parts = []
    for clause, identifiers in (("added", sorted(set(entries_after) - set(entries_before))),
                                ("gone", sorted(set(entries_before) - set(entries_after))),
                                ("changed", sorted(identifier for identifier in set(entries_before) & set(entries_after)
                                                   if entries_before[identifier] != entries_after[identifier]))):
        if identifiers:
            parts.append("%s %s" % (clause, ", ".join(identifiers)))
    if removed_before != removed_after:
        parts.append("removed %s rather than %s" % (removed_after, removed_before))
    return "; ".join(parts)


def smallest_disc(entries):
    """The entry among ENTRIES, the entries of an answer of SOFTWARE_ROUTE, whose kind is DISC_KIND, whose image is not
    downloaded yet, and which weighs the least; the first of them in the catalog's order where two weigh the same, and
    None where there is none."""
    discs = [entry for entry in entries if entry[KIND_MEMBER] == DISC_KIND and not entry[DOWNLOADED_MEMBER]]
    return min(discs, key=lambda entry: entry[SIZE_MEMBER]) if discs else None


def lookup_problems(answer, address):
    """What is wrong with ANSWER, the answer of SOFTWARE_LOOKUP_ROUTE to ADDRESS, a file's address on archive.org, as a
    list of clauses, none for an answer that holds: it has to be `ok` with LOOKUP_FOUND, and its fields have to name
    ADDRESS, the kind DISC_KIND, SHA1_ALGORITHM, a size above `0` and a digest of SHA1_DIGITS lowercase hexadecimal
    digits, as a CD image's entry needs them."""
    if answer.get(OK_MEMBER) is not True or answer.get(REASON_MEMBER) != LOOKUP_FOUND:
        return ["the lookup answered %s rather than %s" % (answer.get(REASON_MEMBER), LOOKUP_FOUND)]
    fields = answer.get(FIELDS_MEMBER, {})
    problems = []
    for member, expected in ((ADDRESS_MEMBER, address), (KIND_MEMBER, DISC_KIND), (ALGORITHM_MEMBER, SHA1_ALGORITHM)):
        if fields.get(member) != expected:
            problems.append("its %s is %s rather than %s" % (member, fields.get(member), expected))
    size = fields.get(SIZE_MEMBER)
    if not isinstance(size, int) or size <= 0:
        problems.append("its size is %s" % size)
    if not isinstance(fields.get(DIGEST_MEMBER), str) or not SHA1_DIGIT.match(fields[DIGEST_MEMBER]):
        problems.append("its digest is %s" % fields.get(DIGEST_MEMBER))
    return problems


def lookup_against_catalog(fields, entries):
    """What differs between FIELDS, the fields a lookup answered, and the entry among ENTRIES that has the same address,
    as a list of clauses about the size and the digest: none where they agree, and none where no entry has that
    address, as then the catalog has nothing to hold them against."""
    same = [entry for entry in entries if entry[ADDRESS_MEMBER] == fields.get(ADDRESS_MEMBER)]
    if not same:
        return []
    return ["its %s is %s, the catalog's %s" % (member, fields.get(member), same[0][member])
            for member in (SIZE_MEMBER, DIGEST_MEMBER) if fields.get(member) != same[0][member]]


def download_outcome(state, identifier):
    """How the download of IDENTIFIER ended, as STATE, DOWNLOAD_MEMBER of an answer of SOFTWARE_ROUTE, says it: the
    outcome, a dict with its reason, once the download of that entry no longer runs; None while it runs, and where STATE
    is no download of IDENTIFIER, as before the admin has taken it."""
    if not isinstance(state, dict) or state.get(ENTRY_MEMBER) != identifier or state.get(RUNNING_MEMBER):
        return None
    return state.get(OUTCOME_MEMBER)


def download_wait_seconds(size):
    """The seconds a download of SIZE bytes is waited for: its size at DOWNLOAD_BYTES_PER_SECOND_LEAST, rounded up, and
    DOWNLOAD_WAIT_SLACK_SECONDS."""
    return math.ceil(size / DOWNLOAD_BYTES_PER_SECOND_LEAST) + DOWNLOAD_WAIT_SLACK_SECONDS


def disc_file_name(identifier):
    """The file name of the image of the entry IDENTIFIER in the Discs folder: the identifier and DISC_IMAGE_SUFFIX."""
    return identifier + DISC_IMAGE_SUFFIX


def disc_image_path(identifier):
    """Where the image of the entry IDENTIFIER stands in the File Viewer's tree once downloaded: DISCS_TREE_PREFIX and
    its file name (disc_file_name())."""
    return DISCS_TREE_PREFIX + disc_file_name(identifier)


def tree_bytes(tree, path):
    """The bytes the entry of the File Viewer's TREE, an answer of FILES_ROUTE, at PATH takes on the card, found at any
    depth of the tree's folders; None where the tree has no entry at PATH."""
    if isinstance(tree, dict):
        if tree.get(PATH_MEMBER) == path and BYTES_MEMBER in tree:
            return tree[BYTES_MEMBER]
        children = tree.values()
    elif isinstance(tree, list):
        children = tree
    else:
        return None
    for child in children:
        found = tree_bytes(child, path)
        if found is not None:
            return found
    return None


def wait_for_download(host, who, identifier, size):
    """Waits for the download of IDENTIFIER, SIZE bytes, on HOST to end, asking SOFTWARE_ROUTE every
    testloop.POLL_SECONDS for at most download_wait_seconds() and keeping WHO's lease meanwhile (lease_kept()), and
    returns its outcome (download_outcome()) and the seconds it took. Notes its progress every
    DOWNLOAD_NOTE_EVERY_SECONDS. Raises CheckFailed where it has not ended by then."""
    seconds = download_wait_seconds(size)
    started = time.monotonic()
    noted = started
    with lease_kept(host, who):
        while True:
            state = software_listing(host).get(DOWNLOAD_MEMBER)
            outcome = download_outcome(state, identifier)
            now = time.monotonic()
            if outcome is not None:
                return outcome, now - started
            if now - started >= seconds:
                raise CheckFailed("the download of %s did not end within %d s: %s" % (identifier, seconds, state))
            if now - noted >= DOWNLOAD_NOTE_EVERY_SECONDS:
                note("%s: %s of %s bytes" % (identifier, (state or {}).get(DONE_MEMBER), (state or {}).get(OF_MEMBER)))
                noted = now
            time.sleep(testloop.POLL_SECONDS)


def added_since(before, after):
    """The identifiers of the entries that AFTER, an answer of SOFTWARE_ROUTE, lists as added (ADDED_ORIGIN) and BEFORE,
    one from earlier, does not list, in the catalog's order."""
    known = {entry[IDENTIFIER_MEMBER] for entry in before[ENTRIES_MEMBER]}
    return [entry[IDENTIFIER_MEMBER] for entry in after[ENTRIES_MEMBER]
            if entry[ORIGIN_MEMBER] == ADDED_ORIGIN and entry[IDENTIFIER_MEMBER] not in known]


class DownloadFailed(CheckFailed):
    """A step after a download's end that does not hold, with the identifier of the entry whose image may be on the
    card."""

    def __init__(self, identifier, message):
        """The failure MESSAGE about the image of the entry IDENTIFIER."""
        super().__init__(message)
        self.identifier = identifier


def disc_removed(host, identifier):
    """Deletes the image of the entry IDENTIFIER from HOST's Discs folder (REMOVE_DISC_ROUTE) and says how that went, as
    a clause, and whether the File Viewer's tree (FILES_ROUTE) then shows it no more. A refusal with REASON_NO_DISC
    counts as removed, as a removal sent again after its answer was lost finds the file gone; the tree decides."""
    path = disc_image_path(identifier)
    query = urllib.parse.urlencode({REMOVE_DISC_NAME_KEY: disc_file_name(identifier)})
    try:
        try:
            testloop.request(host, "%s?%s" % (REMOVE_DISC_ROUTE, query), b"", "POST", repeatable=True)
        except testloop.Refused as refused:
            if refused.reason != REASON_NO_DISC:
                raise
        shown = tree_bytes(json.loads(testloop.request(host, FILES_ROUTE)), path)
    except testloop.TestLoopError as failure:
        return "%s could not be removed: %s" % (path, failure), False
    if shown is not None:
        return "%s still shows in the tree with %s bytes" % (path, shown), False
    return "%s was removed" % path, True


def disc_to_download(host, listing, fields):
    """The entry the software-download check downloads on HOST, and whether the check added it: the smallest disc of
    LISTING, the catalog as it was (smallest_disc()), where it has one whose image is not downloaded yet, or else the
    entry FIELDS, what the lookup answered, describe, saved into the catalog (SOFTWARE_ROUTE) for the system HOST boots
    and the first group. Raises CheckFailed where there is neither."""
    entry = smallest_disc(listing[ENTRIES_MEMBER])
    if entry is not None:
        return entry, False
    booted = listing.get(BOOTED_MEMBER)
    if booted is None:
        raise CheckFailed("the catalog has no disc to download, and the Pi boots no system an entry could name")
    values = dict(fields)
    values[GROUP_MEMBER] = listing[GROUPS_MEMBER][0][IDENTIFIER_MEMBER]
    values[SYSTEMS_MEMBER] = [booted]
    for member in (VERSION_MEMBER, DESCRIPTION_MEMBER, COVER_MEMBER):
        values.setdefault(member, "")
    after = post_json(host, SOFTWARE_ROUTE, {ENTRY_MEMBER: values, REPLACING_MEMBER: None})
    added = added_since(listing, after)
    entry = next((listed for listed in after[ENTRIES_MEMBER] if added and listed[IDENTIFIER_MEMBER] == added[0]), None)
    if entry is None:
        raise CheckFailed("the entry the lookup answered was not added: %s" % after.get(REASON_MEMBER))
    return entry, True


def software_restored(host, listing, config, downloaded):
    """Puts HOST's catalog and machine configuration back as the software-download check found them, and says how that
    went, as a list of clauses, and whether both are as they were.

    LISTING is the catalog's listing from before (software_listing()), CONFIG the bytes of EMULATOR_CONFIG_ROUTE from
    before, and DOWNLOADED the identifier of the entry whose image the check downloaded, or None. That image is deleted
    first (disc_removed()), which the first clause says. Every entry added since LISTING (added_since()) is then taken
    out (SOFTWARE_REMOVE_ROUTE), and the catalog compared with LISTING (catalog_difference()), whose downloaded flags
    are as before once the image is gone. The configuration is written back where it differs, and read back."""
    clauses = []
    same = True
    if downloaded is not None:
        clause, removed = disc_removed(host, downloaded)
        clauses.append(clause)
        same = removed
    try:
        for identifier in added_since(listing, software_listing(host)):
            post_json(host, SOFTWARE_REMOVE_ROUTE, {ENTRY_MEMBER: identifier})
            clauses.append("the added entry %s was taken out" % identifier)
        difference = catalog_difference(catalog_of(listing), catalog_of(software_listing(host)))
    except testloop.TestLoopError as failure:
        clauses.append("the catalog could not be put back: %s" % failure)
        same = False
    else:
        clauses.append("the catalog differs: %s" % difference if difference else "the catalog is as it was")
        same = same and not difference
    clause, written_back = file_put_back(host, EMULATOR_CONFIG_ROUTE, config, EMULATOR_CONFIG_NAME)
    clauses.append(clause)
    return clauses, same and written_back


def downloaded_disc(host, who, listing, fields):
    """Downloads a disc on HOST for WHO's lease, as the software-download check does it after its lookup, and returns the
    entry's identifier and a clause that names it: the entry disc_to_download() picks from LISTING, the catalog as it was, or adds from FIELDS,
    the lookup's answer, started (SOFTWARE_DOWNLOAD_ROUTE) and waited for (wait_for_download()). Its outcome has to be
    DOWNLOAD_FINISHED, which the admin gives only to an image whose size and digest are the entry's
    (SoftwareDownloads::Run() in software_download.cpp); no route reads an image's bytes back, so the digest is not
    computed here. The File Viewer's tree (FILES_ROUTE) then has to show the image at disc_image_path() with the entry's
    size, and the catalog has to say it is downloaded. Raises CheckFailed where one of these does not hold, a
    DownloadFailed with the identifier where the image may be on the card."""
    entry, added = disc_to_download(host, listing, fields)
    identifier = entry[IDENTIFIER_MEMBER]
    size = entry[SIZE_MEMBER]
    note("%s, %d bytes%s, downloads on %s" % (identifier, size, " (added)" if added else "", host))
    started = post_json(host, SOFTWARE_DOWNLOAD_ROUTE, {ENTRY_MEMBER: identifier})
    if started.get(REASON_MEMBER) != DOWNLOAD_STARTED:
        raise CheckFailed("the download of %s answered %s rather than %s"
                          % (identifier, started.get(REASON_MEMBER), DOWNLOAD_STARTED))
    outcome, seconds = wait_for_download(host, who, identifier, size)
    path = disc_image_path(identifier)
    if outcome.get(REASON_MEMBER) != DOWNLOAD_FINISHED:
        # The admin keeps no image of a download that did not finish (SoftwareDownloads::Run()), so none is named.
        raise CheckFailed("the download of %s ended with %s after %d s" % (identifier, outcome, seconds))
    bytes_shown = tree_bytes(json.loads(testloop.request(host, FILES_ROUTE)), path)
    if bytes_shown != size:
        raise DownloadFailed(identifier, "the tree shows %s with %s bytes rather than %d" % (path, bytes_shown, size))
    listed = next((listed for listed in software_listing(host)[ENTRIES_MEMBER]
                   if listed[IDENTIFIER_MEMBER] == identifier), None)
    if listed is None or not listed[DOWNLOADED_MEMBER]:
        raise DownloadFailed(identifier, "the catalog does not say %s is downloaded" % identifier)
    return identifier, "%s%s, %.0f MB in %d s, %s, size and digest checked by the admin, at %s with %d bytes" % (
        identifier, " (added)" if added else "", size / BYTES_PER_MB, seconds, DOWNLOAD_FINISHED, path, bytes_shown)


def check_software_download(host, who):
    """The admin looks up an archive.org file and downloads a disc, and the catalog and the configuration are as they
    were afterwards.

    The check waits for the Workspace (wait_for_workspace()), refuses to start beside a download that runs, and keeps
    the catalog's listing and previous.cfg (EMULATOR_CONFIG_ROUTE). It looks up LOOKUP_ADDRESS (SOFTWARE_LOOKUP_ROUTE),
    whose answer has to hold (lookup_problems()) and agree with the catalog's entry of that address
    (lookup_against_catalog()), and downloads a disc (downloaded_disc()). Then the catalog and the configuration are put
    back and compared, and the image deleted (software_restored()), and the NeXT has to show its Workspace. The line
    names the lookup, the download and the restore.

    Where a step fails, the image is deleted and both are put back before the failure is raised, and run_check() brings the NeXT back to its
    Workspace. An error of any other kind is raised as it is once both are put back."""
    wait_for_workspace(host, who)
    listing = software_listing(host)
    running = listing.get(DOWNLOAD_MEMBER)
    if isinstance(running, dict) and running.get(RUNNING_MEMBER):
        raise CheckFailed("a download of %s runs already; nothing changed" % running.get(ENTRY_MEMBER))
    config = testloop.request(host, EMULATOR_CONFIG_ROUTE)
    downloaded = None
    try:
        note("%s looks up %s" % (host, LOOKUP_ADDRESS))
        answer = post_json(host, SOFTWARE_LOOKUP_ROUTE, {ADDRESS_MEMBER: LOOKUP_ADDRESS},
                               answer_seconds=LOOKUP_ANSWER_SECONDS, timeout=LOOKUP_ANSWER_SECONDS)
        problems = (lookup_problems(answer, LOOKUP_ADDRESS)
                    or lookup_against_catalog(answer[FIELDS_MEMBER], listing[ENTRIES_MEMBER]))
        if problems:
            raise CheckFailed("the lookup of %s: %s" % (LOOKUP_ADDRESS, "; ".join(problems)))
        fields = answer[FIELDS_MEMBER]
        looked_up = "lookup %s, %d bytes, %s %s" % (LOOKUP_FOUND, fields[SIZE_MEMBER], fields[ALGORITHM_MEMBER],
                                                   fields[DIGEST_MEMBER])
        downloaded, download = downloaded_disc(host, who, listing, fields)
    except testloop.TestLoopError as failure:
        image = failure.identifier if isinstance(failure, DownloadFailed) else None
        raise CheckFailed("%s; %s" % (failure, "; ".join(software_restored(host, listing, config, image)[0]))) \
            from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with the catalog and the configuration it had.
        software_restored(host, listing, config, downloaded)
        raise
    clauses, same = software_restored(host, listing, config, downloaded)
    wait_for_workspace(host, who)
    text = "%s; %s; %s; the NeXT shows its Workspace" % (looked_up, download, "; ".join(clauses))
    if not same:
        raise CheckFailed("not everything is as it was: %s" % text)
    return text


def setup_state(host):
    """HOST's setup as GET SETUP_ROUTE answers it, a dict: the systems, the room needed and left, the job under way or
    last run, and what the admin offers."""
    return json.loads(testloop.request(host, SETUP_ROUTE))


def system_in(setup, identifier):
    """The entry of the system IDENTIFIER in SETUP, an answer of SETUP_ROUTE; None where it lists no such system."""
    return next((system for system in setup[SYSTEMS_MEMBER] if system[IDENTIFIER_MEMBER] == identifier), None)


def system_to_fetch(systems):
    """The system among SYSTEMS, the systems of an answer of SETUP_ROUTE, whose disk is not on the card and whose
    archive weighs the least; the first of them in the answer's order where two weigh the same, and None where every
    disk is on the card."""
    missing = [system for system in systems if not system[HERE_MEMBER]]
    return min(missing, key=lambda system: system[SIZE_MEMBER]) if missing else None


def job_running(progress):
    """Whether PROGRESS, the job's record of an answer of SETUP_ROUTE, says a job runs: a record that has not ended
    (FINISHED_AT_MEMBER); False for none."""
    return isinstance(progress, dict) and progress.get(FINISHED_AT_MEMBER) is None


def fetch_outcome(progress, identifier):
    """The record PROGRESS, of an answer of SETUP_ROUTE, once it says the fetch of IDENTIFIER ended; None while it runs,
    and where PROGRESS is no fetch of IDENTIFIER, as before the admin has taken it."""
    if (not isinstance(progress, dict) or progress.get(DO_MEMBER) != FETCH_JOB
            or progress.get(SYSTEM_MEMBER) != identifier or job_running(progress)):
        return None
    return progress


def fetch_wait_seconds(system):
    """The seconds a fetch of SYSTEM, an entry of an answer of SETUP_ROUTE, is waited for: its archive's size as a
    download is given time for (download_wait_seconds()), and its unpacked disk at UNPACK_BYTES_PER_SECOND_LEAST,
    rounded up."""
    return download_wait_seconds(system[SIZE_MEMBER]) + math.ceil(
        system[UNPACKED_MEMBER] / UNPACK_BYTES_PER_SECOND_LEAST)


def wait_for_fetch(host, who, system):
    """Waits for the fetch of SYSTEM, an entry of an answer of SETUP_ROUTE, on HOST to end, asking SETUP_ROUTE every
    testloop.POLL_SECONDS for at most fetch_wait_seconds() and keeping WHO's lease meanwhile (lease_kept()), and returns
    the job's record (fetch_outcome()) and the seconds it took. Notes the step's part every DOWNLOAD_NOTE_EVERY_SECONDS.
    Raises CheckFailed where it has not ended by then."""
    identifier = system[IDENTIFIER_MEMBER]
    seconds = fetch_wait_seconds(system)
    started = time.monotonic()
    noted = started
    with lease_kept(host, who):
        while True:
            progress = setup_state(host).get(PROGRESS_MEMBER)
            outcome = fetch_outcome(progress, identifier)
            now = time.monotonic()
            if outcome is not None:
                return outcome, now - started
            if now - started >= seconds:
                raise CheckFailed("the fetch of %s did not end within %d s: %s" % (identifier, seconds, progress))
            if now - noted >= DOWNLOAD_NOTE_EVERY_SECONDS:
                note("%s: %s" % (identifier, (progress or {}).get(PART_MEMBER)))
                noted = now
            time.sleep(testloop.POLL_SECONDS)


def fetch_stopped(host, who, system):
    """Waits for a fetch of SYSTEM, an entry of an answer of SETUP_ROUTE, that still runs on HOST to end, asking
    SETUP_ROUTE every testloop.POLL_SECONDS for at most fetch_wait_seconds() and keeping WHO's lease meanwhile
    (lease_kept()), and says whether none runs any more. A fetch that runs renames its disk into place once it is
    whole, so a disk deleted before that comes back."""
    identifier = system[IDENTIFIER_MEMBER]
    deadline = time.monotonic() + fetch_wait_seconds(system)
    with lease_kept(host, who):
        while True:
            progress = setup_state(host).get(PROGRESS_MEMBER)
            if not (isinstance(progress, dict) and progress.get(DO_MEMBER) == FETCH_JOB
                    and progress.get(SYSTEM_MEMBER) == identifier and job_running(progress)):
                return True
            if time.monotonic() >= deadline:
                return False
            time.sleep(testloop.POLL_SECONDS)


def system_removed(host, identifier):
    """Deletes the disk the fetch of the system IDENTIFIER wrote on HOST (REMOVE_SYSTEM_ROUTE) and says how that went, as
    a clause, and whether GET SETUP_ROUTE then says its disk is no longer on the card. A refusal with REASON_NO_SYSTEM
    counts as removed, as a removal sent again after its answer was lost finds the disk gone; the setup decides."""
    query = urllib.parse.urlencode({REMOVE_SYSTEM_NAME_KEY: identifier})
    try:
        try:
            testloop.request(host, "%s?%s" % (REMOVE_SYSTEM_ROUTE, query), b"", "POST", repeatable=True)
        except testloop.Refused as refused:
            if refused.reason != REASON_NO_SYSTEM:
                raise
        system = system_in(setup_state(host), identifier)
    except testloop.TestLoopError as failure:
        return "the disk of %s could not be removed: %s" % (identifier, failure), False
    if system is None or system[HERE_MEMBER]:
        return "the disk of %s is still on the card" % identifier, False
    return "the disk of %s was removed" % identifier, True


def fetched_system_restored(host, who, system, config, commit):
    """Puts HOST back as the system-fetch check found it, for WHO's lease, and says how that went, as a list of clauses,
    and whether everything is as it was.

    SYSTEM is the entry of SETUP_ROUTE the check fetched, CONFIG the bytes of EMULATOR_CONFIG_ROUTE from before, and COMMIT the
    kernel HOST runs. A request of the admin's that still waits for the emulator, such as the fetched disk to boot, is
    waited for first (requests_taken()), as its tick writes previous.cfg and would write over the one put back. Where
    previous.cfg differs from CONFIG, as once the NeXT was asked to boot the fetched disk, the
    NeXT is switched off first: NeXTSTEP is shut down from its Power panel where the Workspace shows (power_off()), and a
    NeXT that runs without it is left to the Pi's restart. previous.cfg is then written back and the Pi restarted into
    COMMIT (testloop.restart()), as the emulator holds the disk it boots in memory and reads previous.cfg at the Pi's
    start, and the NeXT has to show its Workspace (wait_for_workspace()). The fetched disk is deleted last
    (system_removed()), once no drive holds it and the fetch no longer runs (fetch_stopped()), and previous.cfg read
    back. A fetch that does not end leaves its disk, and the Pi is then not as it was."""
    identifier = system[IDENTIFIER_MEMBER]
    clauses = []
    same = True
    try:
        requests_taken(host, who)
        if testloop.request(host, EMULATOR_CONFIG_ROUTE) != config:
            state = testloop.system_state(host)
            if workspace_shown(state):
                power_off(host, who)
                clauses.append("NeXTSTEP on the fetched disk was shut down")
            elif testloop.next_running(state):
                clauses.append("the NeXT ran without its Workspace and stopped with the Pi's restart")
            testloop.request(host, EMULATOR_CONFIG_ROUTE, config, "POST", repeatable=True)
            extend_lease(host, who)
            testloop.restart(host, commit)
            wait_for_workspace(host, who)
            clauses.append("previous.cfg was written back and the Pi restarted to its Workspace")
    except testloop.TestLoopError as failure:
        clauses.append("previous.cfg could not be put back: %s" % failure)
        same = False
    try:
        stopped = fetch_stopped(host, who, system)
    except testloop.TestLoopError as failure:
        clauses.append("whether the fetch of %s still runs could not be asked: %s" % (identifier, failure))
        stopped = False
    if stopped:
        clause, removed = system_removed(host, identifier)
        clauses.append(clause)
        same = same and removed
    else:
        clauses.append("the fetch of %s did not end, so its disk was not removed" % identifier)
        same = False
    try:
        written_back = testloop.request(host, EMULATOR_CONFIG_ROUTE) == config
    except testloop.TestLoopError as failure:
        clauses.append("previous.cfg could not be read back: %s" % failure)
        return clauses, False
    clauses.append("previous.cfg is as it was" if written_back else "previous.cfg still differs")
    return clauses, same and written_back


def fetched_disk_compared(host, identifier):
    """Compares the disk the fetch of the system IDENTIFIER wrote on HOST, read back from the card (SYSTEM_DIGEST_ROUTE),
    with the disk of its name in the folder SYSTEM_DISKS_VARIABLE names, by SHA-1, and returns a clause that says how
    they compare, or that none was compared where the variable is unset or the folder holds no such disk. Raises
    CheckFailed where the two differ."""
    folder = os.environ.get(SYSTEM_DISKS_VARIABLE)
    local = os.path.join(folder, identifier + ".dd") if folder else None
    if local is None or not os.path.isfile(local):
        return "its disk was compared with none, as %s names no folder with %s.dd" % (SYSTEM_DISKS_VARIABLE, identifier)
    started = time.monotonic()
    answer = {SYSTEM_DIGEST_READ_MEMBER: 0}
    while SYSTEM_DIGEST_MEMBER not in answer:
        query = urllib.parse.urlencode({REMOVE_SYSTEM_NAME_KEY: identifier,
                                        SYSTEM_DIGEST_FROM_KEY: answer[SYSTEM_DIGEST_READ_MEMBER]})
        # An ask goes on from where the one before left the reading, so a lost answer is not asked again.
        answer = json.loads(testloop.request(host, "%s?%s" % (SYSTEM_DIGEST_ROUTE, query), repeatable=False))
    read_seconds = time.monotonic() - started
    local_hash = hashlib.sha1()
    with open(local, "rb") as disk:
        for piece in iter(lambda: disk.read(LOCAL_DIGEST_READ_BYTES), b""):
            local_hash.update(piece)
    if answer.get(SYSTEM_DIGEST_MEMBER) != local_hash.hexdigest():
        raise CheckFailed("the disk of %s on the card has the SHA-1 %s, and %s has %s"
                          % (identifier, answer.get(SYSTEM_DIGEST_MEMBER), local, local_hash.hexdigest()))
    return "its disk, read back in %d s, has the SHA-1 of %s, %s" % (read_seconds, local, local_hash.hexdigest())


def fetched_and_started(host, who, system):
    """Fetches SYSTEM, an entry of an answer of SETUP_ROUTE, on HOST for WHO's lease and starts the NeXT from its disk,
    and returns a clause that names both.

    The fetch is asked for (SETUP_ROUTE, FETCH_JOB), which has to answer SETUP_ASKED, and waited for (wait_for_fetch()).
    Its record has to end `ok`, and the setup has to say the disk is on the card. NeXTSTEP is then shut down from its
    Power panel (power_off()), the disk route asked to boot the disk (BOOT_DISK_ROUTE), which has to answer
    DISK_BOOTING, the emulator has to take that request (requests_taken()), as Previous refuses the start while it
    waits, and the NeXT started (start_next()), which has to show its Workspace, and the setup has to say the NeXT
    boots that disk. Raises CheckFailed where one of these does not hold."""
    identifier = system[IDENTIFIER_MEMBER]
    note("%s, %d bytes to fetch and %d to unpack, on %s" % (identifier, system[SIZE_MEMBER], system[UNPACKED_MEMBER],
                                                          host))
    asked = post_json(host, SETUP_ROUTE, {DO_MEMBER: FETCH_JOB, SYSTEM_MEMBER: identifier})
    if asked.get(REASON_MEMBER) != SETUP_ASKED:
        raise CheckFailed("the fetch of %s answered %s rather than %s"
                          % (identifier, asked.get(REASON_MEMBER), SETUP_ASKED))
    record, fetch_seconds = wait_for_fetch(host, who, system)
    if record.get(OK_MEMBER) is not True:
        raise CheckFailed("the fetch of %s ended after %d s with %s" % (identifier, fetch_seconds,
                                                                        record.get(FAILED_MEMBER)))
    if not system_in(setup_state(host), identifier)[HERE_MEMBER]:
        raise CheckFailed("the fetch of %s ended ok, but the setup says its disk is not on the card" % identifier)
    compared = fetched_disk_compared(host, identifier)
    note("NeXTSTEP on %s shuts down, and the NeXT boots %s" % (host, identifier))
    power_off(host, who)
    booted = post_json(host, BOOT_DISK_ROUTE, {DISK_MEMBER: identifier})
    if booted.get(REASON_MEMBER) != DISK_BOOTING:
        raise CheckFailed("the disk route answered %s rather than %s for %s"
                          % (booted.get(REASON_MEMBER), DISK_BOOTING, identifier))
    requests_taken(host, who)
    start_seconds = start_next(host, who)
    if not system_in(setup_state(host), identifier)[BOOTING_MEMBER]:
        raise CheckFailed("the NeXT showed a Workspace, but the setup says it does not boot %s" % identifier)
    return "%s fetched and unpacked in %d s, %.0f MB; %s; and its Workspace %d s after the NeXT started" % (
        identifier, fetch_seconds, system[SIZE_MEMBER] / BYTES_PER_MB, compared, start_seconds)


def check_system_fetch(host, who):
    """The admin fetches a disk system from the first of its sources (kSystemSources in system_fetch.hpp) and the NeXT
    starts from it, and the Pi is as it was afterwards.

    The check waits for the Workspace (wait_for_workspace()), and changes nothing where the admin's setup takes no
    FETCH_JOB (SETUP_CAPABILITY, the list of jobs it takes), where a job runs, where every system's disk is on the card, or where the card has less room than
    the setup needs (NEEDS_MEMBER). It keeps previous.cfg (EMULATOR_CONFIG_ROUTE), fetches the smallest system not on
    the card (system_to_fetch()) and starts the NeXT from it (fetched_and_started()). Then previous.cfg is put back, the
    Pi restarted and the disk deleted (fetched_system_restored()), and the NeXT has to show its Workspace. The line
    names the fetch, the start and the restore.

    Where a step fails, the Pi's state and log are kept as the failure left them (saved_evidence()), the Pi is put back
    the same way, and the failure is raised as EvidenceKept, naming where they are; run_check() brings the NeXT back to
    its Workspace. An error of any other kind is raised as it is once the Pi is put back."""
    wait_for_workspace(host, who)
    setup = setup_state(host)
    if FETCH_JOB not in setup.get(CAPABILITIES_MEMBER, {}).get(SETUP_CAPABILITY, []):
        raise CheckFailed("the admin takes no %s (%s); nothing changed" % (FETCH_JOB, setup.get(CAPABILITIES_MEMBER)))
    if job_running(setup.get(PROGRESS_MEMBER)):
        raise CheckFailed("a job runs already: %s; nothing changed" % setup[PROGRESS_MEMBER])
    system = system_to_fetch(setup[SYSTEMS_MEMBER])
    if system is None:
        raise CheckFailed("every system's disk is on the card already; nothing changed")
    room = setup.get(ROOM_MEMBER)
    if not isinstance(room, int) or room < setup[NEEDS_MEMBER]:
        raise CheckFailed("the card has %s bytes free, and the setup needs %d; nothing changed"
                          % (room, setup[NEEDS_MEMBER]))
    config = testloop.request(host, EMULATOR_CONFIG_ROUTE)
    commit = testloop.status(host).get("commit")
    try:
        started = fetched_and_started(host, who, system)
    except testloop.TestLoopError as failure:
        # The restore restarts the Pi into the disk it booted before, so what the NeXT did on the fetched disk is kept first.
        evidence = saved_evidence(host, SYSTEM_FETCH_STEP)
        restored = fetched_system_restored(host, who, system, config, commit)[0]
        raise EvidenceKept("%s; %s; %s" % (failure, evidence, "; ".join(restored))) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi with the disk it booted and without the fetched one.
        fetched_system_restored(host, who, system, config, commit)
        raise
    clauses, same = fetched_system_restored(host, who, system, config, commit)
    wait_for_workspace(host, who)
    text = "%s; %s; the NeXT shows its Workspace" % (started, "; ".join(clauses))
    if not same:
        raise CheckFailed("not everything is as it was: %s" % text)
    return text


def first_start_shown(state):
    """Whether STATE, the structured state or a state event's, says Previous waits in the first start's dialog
    (FIRST_START_DIALOG)."""
    return (state.get(testloop.PREVIOUS_MEMBER) or {}).get(testloop.DIALOG_MEMBER) == FIRST_START_DIALOG


def first_system_named(host, identifier):
    """Has HOST's next start fetch the system IDENTIFIER, as a card Raspberry Pi Imager wrote would (FIRST_SYSTEM_ROUTE),
    or removes that name where IDENTIFIER is None."""
    query = "" if identifier is None else "?" + urllib.parse.urlencode({FIRST_SYSTEM_NAME_KEY: identifier})
    testloop.request(host, FIRST_SYSTEM_ROUTE + query, b"", "POST", repeatable=True)


def screen_kept(host, path):
    """Writes HOST's screen (testloop.screenshot()) to PATH for whoever reads the check's line, and notes where the Pi
    gives none, as the check goes on without it."""
    try:
        with open(path, "wb") as file:
            file.write(testloop.screenshot(host))
    except testloop.TestLoopError as failure:
        note("no screen kept in %s: %s" % (path, failure))


def wait_for_welcome_panel(host, who):
    """Waits until the NeXT on HOST shows the panel in which a freshly fetched system asks for a language and a keyboard
    (WELCOME_PANEL_SCREEN), found on screenshots (testloop.wait_for_screen()) for up to START_WAIT_SECONDS while WHO's
    lease is kept. Raises testloop.TestLoopError where it does not show by then."""
    with lease_kept(host, who):
        testloop.wait_for_screen(host, WELCOME_PANEL_SCREEN, START_WAIT_SECONDS)


def first_started(host, who, system, commit, folder):
    """Starts HOST for WHO as a card's first start that fetches SYSTEM, an entry of an answer of SETUP_ROUTE, and returns
    a clause that names how it went.

    The system is named (first_system_named()), NeXTSTEP shut down from its Power panel (power_off()) and the Pi restarted
    into COMMIT (testloop.restart()). Previous then has to wait in the first start's dialog (first_start_shown()), whose
    screen is kept in FOLDER where the Pi gives one (FIRST_START_SCREEN_FORMAT); the fetch has to end ok (wait_for_fetch()), the NeXT has to
    show the Welcome panel the fetched disk starts to (wait_for_welcome_panel()), and where it does not, its screen is kept as well
    (FIRST_START_NEXT_SCREEN_FORMAT); the setup has to say it boots the system's disk, and the log since the start has to hold the line
    of the disk put on the card (FIRST_START_DONE_LINE) and of the machine set for it (FIRST_START_MACHINE_LINE). Raises
    CheckFailed where one of these does not hold."""
    identifier = system[IDENTIFIER_MEMBER]
    note("%s, %d bytes to fetch and %d to unpack, on %s's first start" % (identifier, system[SIZE_MEMBER],
                                                                        system[UNPACKED_MEMBER], host))
    first_system_named(host, identifier)
    power_off(host, who)
    extend_lease(host, who)
    testloop.restart(host, commit)
    wait_on_state_stream(host, who, first_start_shown, FIRST_START_SHOWN_SECONDS,
                         "Previous did not wait in the first start's dialog")
    screen_kept(host, os.path.join(folder, FIRST_START_SCREEN_FORMAT % identifier))
    record, fetch_seconds = wait_for_fetch(host, who, system)
    if record.get(OK_MEMBER) is not True:
        raise CheckFailed("the first start's fetch of %s ended after %d s with %s"
                          % (identifier, fetch_seconds, record.get(FAILED_MEMBER)))
    started = time.monotonic()
    try:
        wait_for_welcome_panel(host, who)
    except testloop.TestLoopError:
        # What the NeXT shows in its place is kept before the restore restarts the Pi.
        screen_kept(host, os.path.join(folder, FIRST_START_NEXT_SCREEN_FORMAT % identifier))
        raise
    shown_seconds = time.monotonic() - started
    if not system_in(setup_state(host), identifier)[BOOTING_MEMBER]:
        raise CheckFailed("the NeXT showed the Welcome panel after the first start, but the setup says it does not boot %s"
                          % identifier)
    log = testloop.log_since_start(host)
    missing = [line for line in (FIRST_START_DONE_LINE % identifier, FIRST_START_MACHINE_LINE) if line not in log]
    if missing:
        raise CheckFailed("the log since the first start of %s lacks %s" % (identifier, " and ".join(missing)))
    return "%s fetched and unpacked on the first start in %d s, %.0f MB, and its Welcome panel %d s later" % (
        identifier, fetch_seconds, system[SIZE_MEMBER] / BYTES_PER_MB, shown_seconds)


def first_start_restored(host, who, system, config, commit):
    """Puts HOST back for WHO after a first start of SYSTEM, as fetched_system_restored() does after the system-fetch
    check, with the first start's name of its system removed first, so no later start is one, and the Pi restarted to
    its Workspace where Previous still waits in the first start's dialog (first_start_shown()), as after a fetch that
    failed. Says how that went, as a list of clauses, and whether everything is as it was."""
    clauses = []
    try:
        first_system_named(host, None)
        # A first start that did not put its disk on the card keeps the NeXT from starting until the Pi starts again.
        if first_start_shown(testloop.system_state(host)):
            extend_lease(host, who)
            testloop.restart(host, commit)
            wait_for_workspace(host, who)
            clauses.append("the first start was left and the Pi restarted to its Workspace")
    except testloop.TestLoopError as failure:
        restored, _ = fetched_system_restored(host, who, system, config, commit)
        return clauses + ["the first start could not be left: %s" % failure] + restored, False
    restored, same = fetched_system_restored(host, who, system, config, commit)
    return clauses + restored, same


def check_first_start(host, who):
    """A card's first start fetches its system, puts its disk on the card and starts the NeXT from it, for each of
    FIRST_START_SYSTEMS whose disk is not on the card, and the Pi is as it was afterwards.

    For each, the check waits for the Workspace and changes nothing where a job runs or the card has less room than the
    setup needs (NEEDS_MEMBER). It keeps previous.cfg (EMULATOR_CONFIG_ROUTE), starts the Pi as a first start of the
    system (first_started()), then unnames the system, puts previous.cfg back, restarts the Pi and deletes the disk
    (first_start_restored()), and the NeXT has to show its Workspace. A system whose disk is on the card already is
    named as left out, as its first start would fetch nothing. The screens of the first starts are kept in a folder of
    the check's own, which the line names. Where a step fails, the Pi's state and log are kept as the failure left them
    (saved_evidence()), the Pi is put back the same way, and the failure is raised as EvidenceKept."""
    folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % FIRST_START_STEP)
    commit = testloop.status(host).get("commit")
    clauses = []
    for identifier in FIRST_START_SYSTEMS:
        wait_for_workspace(host, who)
        setup = setup_state(host)
        system = system_in(setup, identifier)
        if system is None or system[HERE_MEMBER]:
            clauses.append("%s left out, as its disk is on the card already" % identifier)
            continue
        if job_running(setup.get(PROGRESS_MEMBER)):
            raise CheckFailed("a job runs already: %s; nothing changed" % setup[PROGRESS_MEMBER])
        room = setup.get(ROOM_MEMBER)
        if not isinstance(room, int) or room < setup[NEEDS_MEMBER]:
            raise CheckFailed("the card has %s bytes free, and the setup needs %d; nothing changed"
                              % (room, setup[NEEDS_MEMBER]))
        config = testloop.request(host, EMULATOR_CONFIG_ROUTE)
        try:
            started = first_started(host, who, system, commit, folder)
        except testloop.TestLoopError as failure:
            evidence = saved_evidence(host, FIRST_START_STEP)
            restored = first_start_restored(host, who, system, config, commit)[0]
            raise EvidenceKept("%s; %s; %s" % (failure, evidence, "; ".join(restored))) from failure
        except Exception:
            first_start_restored(host, who, system, config, commit)
            raise
        restored, same = first_start_restored(host, who, system, config, commit)
        text = "%s; %s" % (started, "; ".join(restored))
        if not same:
            raise CheckFailed("not everything is as it was: %s" % text)
        clauses.append(text)
    wait_for_workspace(host, who)
    return "%s; the screens are in %s; the NeXT shows its Workspace" % ("; ".join(clauses), folder)


def disks_shown(tree):
    """The entries of the File Viewer's TREE, an answer of FILES_ROUTE, inside DISKS_TREE_PATH at any depth, as a dict:
    each entry's path with the bytes it takes on the card, None for a folder. The tree shows every known system's disk
    and every copy in the folder of copies, so two of these show a disk or a copy that came, went or changed its size."""
    shown = {}

    def walk(node):
        """Adds NODE, a part of TREE, and everything inside it to SHOWN."""
        if isinstance(node, dict):
            path = node.get(PATH_MEMBER)
            if isinstance(path, str) and path.startswith(DISKS_TREE_PATH + "/"):
                shown[path] = node.get(BYTES_MEMBER)
            children = node.values()
        elif isinstance(node, list):
            children = node
        else:
            return
        for child in children:
            walk(child)

    walk(tree)
    return shown


def disks_on(host):
    """The disks and copies HOST's File Viewer shows (disks_shown())."""
    return disks_shown(json.loads(testloop.request(host, FILES_ROUTE)))


def backups_since(before, after):
    """The file names of the copies AFTER shows in BACKUPS_TREE_PATH that BEFORE does not, both of disks_shown(), in
    alphabetical order."""
    prefix = BACKUPS_TREE_PATH + "/"
    return sorted(path[len(prefix):] for path in set(after) - set(before)
                  if path.startswith(prefix) and after[path] is not None)


def disks_difference(before, after):
    """What differs between BEFORE and AFTER, both of disks_shown(), as a clause: the paths that came, went or changed
    their size; empty where the two are the same."""
    parts = []
    for clause, paths in (("came", sorted(set(after) - set(before))), ("went", sorted(set(before) - set(after))),
                          ("changed", sorted(path for path in set(before) & set(after)
                                             if before[path] != after[path]))):
        if paths:
            parts.append("%s %s" % (clause, ", ".join(paths)))
    return "; ".join(parts)


def copy_outcome(progress, job, identifier):
    """The record PROGRESS, of an answer of SETUP_ROUTE, once it says the copy JOB (BACKUP_JOB or RESTORE_JOB) of the
    system IDENTIFIER ended; None while it runs, and where PROGRESS is no such copy."""
    if (not isinstance(progress, dict) or progress.get(DO_MEMBER) != job
            or progress.get(SYSTEM_MEMBER) != identifier or job_running(progress)):
        return None
    return progress


def wait_for_copy(host, who, job, identifier):
    """Waits for the copy JOB of the system IDENTIFIER on HOST to end, asking SETUP_ROUTE every testloop.POLL_SECONDS
    for at most COPY_WAIT_SECONDS and keeping WHO's lease meanwhile (lease_kept()), and returns its record
    (copy_outcome()) and the seconds it took. Raises CheckFailed where it has not ended by then."""
    started = time.monotonic()
    with lease_kept(host, who):
        while True:
            progress = setup_state(host).get(PROGRESS_MEMBER)
            outcome = copy_outcome(progress, job, identifier)
            now = time.monotonic()
            if outcome is not None:
                return outcome, now - started
            if now - started >= COPY_WAIT_SECONDS:
                raise CheckFailed("the %s of %s did not end within %d s: %s" % (job, identifier, COPY_WAIT_SECONDS,
                                                                               progress))
            time.sleep(testloop.POLL_SECONDS)


def copy_asked(host, route, body, job):
    """Asks HOST for the copy JOB through ROUTE (BACKUP_ROUTE or RESTORE_ROUTE) with BODY, a dict, once. Raises
    CheckFailed where the admin does not answer SETUP_ASKED."""
    asked = post_json(host, route, body)
    if asked.get(REASON_MEMBER) != SETUP_ASKED:
        raise CheckFailed("the %s answered %s rather than %s" % (job, asked.get(REASON_MEMBER), SETUP_ASKED))


def copied(host, who, route, body, job, identifier):
    """Has HOST make the copy JOB of the system IDENTIFIER through ROUTE with BODY (copy_asked()) and waits for it
    (wait_for_copy()), and returns the seconds it took. Raises CheckFailed where it does not end ok."""
    copy_asked(host, route, body, job)
    record, seconds = wait_for_copy(host, who, job, identifier)
    if record.get(OK_MEMBER) is not True:
        raise CheckFailed("the %s of %s ended after %.1f s with %s" % (job, identifier, seconds,
                                                                     record.get(FAILED_MEMBER)))
    return seconds


def card_held(host):
    """Has HOST's emulator core hold the card for CARD_HOLD_MS (CARD_HOLD_ROUTE), asking again after
    CARD_HOLD_PENDING_SECONDS while the route refuses with REASON_CARD_HOLD_PENDING, CARD_HOLD_TRIES times in all.
    Raises CheckFailed where no hold was taken."""
    path = "%s?%s" % (CARD_HOLD_ROUTE, urllib.parse.urlencode({CARD_HOLD_MS_KEY: CARD_HOLD_MS}))
    for _ in range(CARD_HOLD_TRIES):
        try:
            testloop.request(host, path, b"", "POST")
            return
        except testloop.Refused as refused:
            if refused.reason != REASON_CARD_HOLD_PENDING:
                raise
        time.sleep(CARD_HOLD_PENDING_SECONDS)
    raise CheckFailed("the emulator's core took no hold of the card in %d tries" % CARD_HOLD_TRIES)


def open_disk_lines(host, identifier):
    """The lines of HOST's log since its start (testloop.log_since_start()) that say the Pi left the disk of the system
    IDENTIFIER because it is open: each holds OPEN_FILE_KEPT_START, OPEN_FILE_KEPT_END and the identifier."""
    return [line for line in testloop.log_since_start(host).splitlines()
            if OPEN_FILE_KEPT_START in line and OPEN_FILE_KEPT_END in line and identifier in line]


def open_disk_kept(host, who, identifier):
    """Backs up the test disk of the system IDENTIFIER on HOST and asks to remove that disk while the backup has it
    open, and returns the seconds the backup took and a clause that names how the removal ended.

    The backup is asked for (copy_asked()), which opens the disk at once, and the emulator's core then holds the card
    (card_held()), so the copy cannot end while REMOVE_SYSTEM_ROUTE is asked to remove the disk. The route has to
    refuse with REASON_SYSTEM_NOT_REMOVED, and the setup has to say the backup still runs. The backup has to end ok
    (wait_for_copy()), and the Pi's log since its start has to hold one line more that says the disk was left because
    it is open (open_disk_lines()). Raises CheckFailed where one of these does not hold."""
    lines_before = len(open_disk_lines(host, identifier))
    copy_asked(host, BACKUP_ROUTE, {SYSTEM_MEMBER: identifier}, BACKUP_JOB)
    card_held(host)
    query = urllib.parse.urlencode({REMOVE_SYSTEM_NAME_KEY: identifier})
    try:
        testloop.request(host, "%s?%s" % (REMOVE_SYSTEM_ROUTE, query), b"", "POST", repeatable=False)
        raise CheckFailed("the disk of %s was removed while its backup had it open" % identifier)
    except testloop.Refused as refused:
        if refused.reason != REASON_SYSTEM_NOT_REMOVED:
            raise CheckFailed("the removal of %s while its backup had it open answered %d %s rather than %s"
                              % (identifier, refused.status, refused.reason, REASON_SYSTEM_NOT_REMOVED)) from refused
    progress = setup_state(host).get(PROGRESS_MEMBER)
    if not (job_running(progress) and progress.get(DO_MEMBER) == BACKUP_JOB):
        raise CheckFailed("the removal of %s was asked for only once its backup had ended: %s" % (identifier, progress))
    record, seconds = wait_for_copy(host, who, BACKUP_JOB, identifier)
    if record.get(OK_MEMBER) is not True:
        raise CheckFailed("the backup of %s ended after %.1f s with %s once its disk was not removed"
                          % (identifier, seconds, record.get(FAILED_MEMBER)))
    lines = open_disk_lines(host, identifier)
    if len(lines) <= lines_before:
        raise CheckFailed("the removal of %s was refused, but the log holds no new line %r...%r"
                          % (identifier, OPEN_FILE_KEPT_START, OPEN_FILE_KEPT_END))
    return seconds, "the removal of the disk during its backup was refused with %s, and the log says %r" % (
        REASON_SYSTEM_NOT_REMOVED, lines[-1].strip())


def held_restore_refused(host, who, identifier, backup):
    """Restores the copy BACKUP over the test disk of the system IDENTIFIER on HOST and puts that disk into the NeXT's
    first drive while the copy runs, and returns a clause that names how the restore ended.

    The restore is asked for (copy_asked()), and the emulator's core then holds the card (card_held()), so the copy
    cannot move on while the disk route is asked to boot the disk (BOOT_DISK_ROUTE), which has to answer DISK_BOOTING.
    The setup then has to say the restore still runs, so the drive's request reached the emulator before the copy's
    last step. The restore has to end with REASON_MACHINE_IS_RUNNING, and the Pi's log since its start has to hold one
    PLACE_HELD_LINE more than before. Raises CheckFailed where one of these does not hold."""
    lines_before = testloop.log_since_start(host).count(PLACE_HELD_LINE)
    copy_asked(host, RESTORE_ROUTE, {SYSTEM_MEMBER: identifier, BACKUP_MEMBER: backup}, RESTORE_JOB)
    card_held(host)
    booted = post_json(host, BOOT_DISK_ROUTE, {DISK_MEMBER: identifier})
    if booted.get(REASON_MEMBER) != DISK_BOOTING:
        raise CheckFailed("the disk route answered %s rather than %s for %s"
                          % (booted.get(REASON_MEMBER), DISK_BOOTING, identifier))
    progress = setup_state(host).get(PROGRESS_MEMBER)
    if not (job_running(progress) and progress.get(DO_MEMBER) == RESTORE_JOB):
        raise CheckFailed("the disk went into the drive only once the restore had ended: %s" % progress)
    record, seconds = wait_for_copy(host, who, RESTORE_JOB, identifier)
    failed = record.get(FAILED_MEMBER)
    reason = failed.get(FAILED_REASON_MEMBER) if isinstance(failed, dict) else None
    if record.get(OK_MEMBER) is not False or reason != REASON_MACHINE_IS_RUNNING:
        raise CheckFailed("the restore of %s with its disk in a drive ended with ok %s and %s rather than %s"
                          % (identifier, record.get(OK_MEMBER), failed, REASON_MACHINE_IS_RUNNING))
    lines_after = testloop.log_since_start(host).count(PLACE_HELD_LINE)
    if lines_after <= lines_before:
        raise CheckFailed("the restore of %s failed with %s, but the log holds no new line %r"
                          % (identifier, reason, PLACE_HELD_LINE.strip()))
    return "a restore with the disk put into a drive during it ended after %.1f s with %s, and the log says the copy " \
           "was not put in place" % (seconds, reason)


def copy_stopped(host, who):
    """Waits for a job that still runs on HOST to end, asking SETUP_ROUTE every testloop.POLL_SECONDS for at most
    COPY_WAIT_SECONDS and keeping WHO's lease meanwhile (lease_kept()), and says whether none runs any more. A copy
    that runs writes its file until it ends, so one removed before that comes back."""
    deadline = time.monotonic() + COPY_WAIT_SECONDS
    with lease_kept(host, who):
        while job_running(setup_state(host).get(PROGRESS_MEMBER)):
            if time.monotonic() >= deadline:
                return False
            time.sleep(testloop.POLL_SECONDS)
    return True


def backup_removed(host, name):
    """Deletes the copy NAME from HOST's folder of copies (REMOVE_BACKUP_ROUTE) and says how that went, as a clause, and
    whether it went. A refusal with REASON_NO_BACKUP counts as removed, as a removal sent again after its answer was
    lost finds the copy gone; the comparison of the disks afterwards decides."""
    query = urllib.parse.urlencode({REMOVE_BACKUP_NAME_KEY: name})
    try:
        try:
            testloop.request(host, "%s?%s" % (REMOVE_BACKUP_ROUTE, query), b"", "POST", repeatable=True)
        except testloop.Refused as refused:
            if refused.reason != REASON_NO_BACKUP:
                raise
    except testloop.TestLoopError as failure:
        return "the copy %s could not be removed: %s" % (name, failure), False
    return "the copy %s was removed" % name, True


def held_restore_undone(host, who, identifier, shown, config, commit):
    """Puts HOST back as the held-restore check found it, for WHO's lease, and says how that went, as a list of
    clauses, and whether everything is as it was.

    IDENTIFIER is the system whose name the test disk took, SHOWN the disks and copies from before (disks_on()), CONFIG
    the bytes of EMULATOR_CONFIG_ROUTE from before, and COMMIT the kernel HOST runs. A copy that still runs is waited
    for first (copy_stopped()), and a request of the admin's that waits for the emulator (requests_taken()), as its
    tick writes previous.cfg. Where previous.cfg differs from CONFIG, as once the test disk went into a drive, NeXTSTEP
    is shut down from its Power panel where the Workspace shows (power_off()), previous.cfg written back and the Pi
    restarted into COMMIT (testloop.restart()), which takes the disk out of the drive, and the NeXT has to show its
    Workspace. Every copy that came since SHOWN is then deleted (backup_removed()), and the test disk
    (system_removed()). previous.cfg has to be CONFIG byte for byte, and the disks and copies have to be SHOWN."""
    clauses = []
    same = True
    try:
        if not copy_stopped(host, who):
            clauses.append("a copy still runs after %d s" % COPY_WAIT_SECONDS)
            same = False
        requests_taken(host, who)
        if testloop.request(host, EMULATOR_CONFIG_ROUTE) != config:
            state = testloop.system_state(host)
            if workspace_shown(state):
                power_off(host, who)
                clauses.append("NeXTSTEP was shut down")
            elif testloop.next_running(state):
                clauses.append("the NeXT ran without its Workspace and stopped with the Pi's restart")
            testloop.request(host, EMULATOR_CONFIG_ROUTE, config, "POST", repeatable=True)
            extend_lease(host, who)
            testloop.restart(host, commit)
            wait_for_workspace(host, who)
            clauses.append("previous.cfg was written back and the Pi restarted to its Workspace")
    except testloop.TestLoopError as failure:
        clauses.append("previous.cfg could not be put back: %s" % failure)
        same = False
    try:
        backups = backups_since(shown, disks_on(host))
    except testloop.TestLoopError as failure:
        clauses.append("the copies could not be listed: %s" % failure)
        backups = []
        same = False
    for name in backups:
        clause, removed = backup_removed(host, name)
        clauses.append(clause)
        same = same and removed
    clause, removed = system_removed(host, identifier)
    clauses.append(clause)
    same = same and removed
    try:
        written_back = testloop.request(host, EMULATOR_CONFIG_ROUTE) == config
        difference = disks_difference(shown, disks_on(host))
    except testloop.TestLoopError as failure:
        clauses.append("previous.cfg and the disks could not be read back: %s" % failure)
        return clauses, False
    clauses.append("previous.cfg is as it was byte for byte" if written_back else "previous.cfg still differs")
    clauses.append("the disks and copies differ: %s" % difference if difference else "the disks and copies are as "
                   "they were")
    return clauses, same and written_back and not difference


def check_held_restore(host, who):
    """A restore never puts its copy over a disk that a drive took while the copy ran, and the Pi is as it was
    afterwards.

    The check waits for the Workspace (wait_for_workspace()), and changes nothing where a job runs or every system's
    disk is on the card. It keeps previous.cfg (EMULATOR_CONFIG_ROUTE) and the disks and copies the File Viewer shows
    (disks_on()), and writes a test disk under the name of the smallest system not on the card (MAKE_DISK_ROUTE,
    system_to_fetch()), so it never copies over one of the owner's disks. A backup of that disk has to end ok while a
    removal of the disk it holds open is refused and logged (open_disk_kept()), and a restore of the backup over it has
    to end ok (copied()). A second restore then has the disk put into a drive while it runs, and has to fail
    (held_restore_refused()). Then the drive, previous.cfg, the copy and the test disk are put back
    (held_restore_undone()), and the NeXT has to show its Workspace. The line names both copies, the refused removal,
    both restores and the clean-up.

    Where a step fails, the Pi's state and log are kept as the failure left them (saved_evidence()), the Pi is put back
    the same way, and the failure is raised as EvidenceKept, naming where they are; run_check() brings the NeXT back to
    its Workspace. An error of any other kind is raised as it is once the Pi is put back."""
    wait_for_workspace(host, who)
    setup = setup_state(host)
    if job_running(setup.get(PROGRESS_MEMBER)):
        raise CheckFailed("a job runs already: %s; nothing changed" % setup[PROGRESS_MEMBER])
    system = system_to_fetch(setup[SYSTEMS_MEMBER])
    if system is None:
        raise CheckFailed("every system's disk is on the card, so no test disk can take a system's name; nothing "
                          "changed")
    identifier = system[IDENTIFIER_MEMBER]
    config = testloop.request(host, EMULATOR_CONFIG_ROUTE)
    commit = testloop.status(host).get("commit")
    shown = disks_on(host)
    try:
        note("%s writes a test disk as %s" % (host, identifier))
        testloop.request(host, "%s?%s" % (MAKE_DISK_ROUTE, urllib.parse.urlencode({MAKE_DISK_NAME_KEY: identifier})),
                         b"", "POST", timeout=MAKE_DISK_SECONDS, answer_seconds=MAKE_DISK_SECONDS)
        backup_seconds, kept = open_disk_kept(host, who, identifier)
        backups = backups_since(shown, disks_on(host))
        if len(backups) != 1:
            raise CheckFailed("the backup of %s ended ok, but the folder of copies shows %s new" % (identifier, backups))
        restore_seconds = copied(host, who, RESTORE_ROUTE, {SYSTEM_MEMBER: identifier, BACKUP_MEMBER: backups[0]},
                                 RESTORE_JOB, identifier)
        held = held_restore_refused(host, who, identifier, backups[0])
    except testloop.TestLoopError as failure:
        evidence = saved_evidence(host, HELD_RESTORE_STEP)
        restored = held_restore_undone(host, who, identifier, shown, config, commit)[0]
        raise EvidenceKept("%s; %s; %s" % (failure, evidence, "; ".join(restored))) from failure
    except Exception:
        # A fault of the check itself still leaves the Pi without the test disk, its copy and the drive it took.
        held_restore_undone(host, who, identifier, shown, config, commit)
        raise
    clauses, same = held_restore_undone(host, who, identifier, shown, config, commit)
    wait_for_workspace(host, who)
    text = "test disk %s backed up as %s in %.1f s and restored in %.1f s; %s; %s; %s; the NeXT shows its Workspace" % (
        identifier, backups[0], backup_seconds, restore_seconds, kept, held, "; ".join(clauses))
    if not same:
        raise CheckFailed("not everything is as it was: %s" % text)
    return text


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
            raise CheckFailed("%s within %d s" % (" and ".join(missing), NETWORK_LINES_WAIT_SECONDS))
        time.sleep(testloop.POLL_SECONDS)


def check_network(host):
    """The log since HOST's start holds the line that says the Pi answers to its name and the line that says its clock
    is set from NTP (wait_for_network_lines()). After a start of a series (--starts) it tells whether the network
    came up in that start. Where a line is missing, the failure also says where HOST's system state and log since its start are kept
    (saved_evidence()), so the start can be read after the Pi has started again."""
    try:
        wait_for_network_lines(host)
    except CheckFailed as failure:
        raise CheckFailed("%s; %s" % (failure, saved_evidence(host, NETWORK_STEP))) from failure
    return "answers to its name and its clock is set from NTP"


def check_usb(host):
    """Names every USB transfer error (USB_TRANSFER_ERROR_PATTERN) and every request a USB hub could not make on one of
    its ports (HUB_PORT_FAILURE_PATTERN) in HOST's log since its start (testloop.log_since_start()): USB_CLEAN_TEXT
    where there is none, else the count of each and each line in quotes (USB_ERRORS_FORMAT). It holds wherever the log
    can be read, because a Pi that answers after such a line has survived it; a Pi that halts at one fails the network
    check before it, as its network never comes up. Raises testloop.TestLoopError where the log cannot be read."""
    lines = testloop.log_since_start(host).splitlines()
    transfer_errors = [line.strip() for line in lines if USB_TRANSFER_ERROR_PATTERN.search(line)]
    port_failures = [line.strip() for line in lines if HUB_PORT_FAILURE_PATTERN.search(line)]
    if not transfer_errors and not port_failures:
        return USB_CLEAN_TEXT
    quoted = USB_LINES_SEPARATOR.join('"%s"' % line for line in transfer_errors + port_failures)
    return USB_ERRORS_FORMAT % (len(transfer_errors), len(port_failures), quoted)


def saved_evidence(host, name):
    """Keeps what HOST shows of a start that is given up, before anything is started again: its structured state
    (testloop.system_state(), STATE_FILE_FORMAT) and its log since its start (testloop.log_since_start(),
    LOG_FILE_FORMAT), in a new folder named after the check or step NAME (FOLDER_PREFIX_FORMAT), with HOST's name and
    the UTC time of the incident in their names (EVIDENCE_TIME_FORMAT). Says where, as a clause of a failure's message. Says why where the
    state (STATE_UNREADABLE_FORMAT) or the log (LOG_UNREADABLE_FORMAT) could not be read, and keeps the other. Makes no
    folder where neither could be read."""
    stamp = "%s-%s" % (testloop.split_port(host)[0],
                       datetime.datetime.now(datetime.timezone.utc).strftime(EVIDENCE_TIME_FORMAT))
    unreadable = []
    saved = []
    try:
        state = json.dumps(testloop.system_state(host), indent=STATE_FILE_INDENT)
    except (testloop.TestLoopError, ValueError) as failure:
        unreadable.append(STATE_UNREADABLE_FORMAT % failure)
    else:
        saved.append((STATE_FILE_FORMAT, state, "its system state in %s"))
    try:
        log = testloop.log_since_start(host)
    except testloop.TestLoopError as failure:
        unreadable.append(LOG_UNREADABLE_FORMAT % failure)
    else:
        saved.append((LOG_FILE_FORMAT, log, "the Pi's log since its start in %s"))
    kept = []
    if saved:
        folder = tempfile.mkdtemp(prefix=FOLDER_PREFIX_FORMAT % name)
        for file_format, content, clause in saved:
            path = os.path.join(folder, file_format % stamp)
            testloop.save(path, content.encode("utf-8"))
            kept.append(clause % path)
    return " and ".join(kept + unreadable)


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
    started the NeXT there says: its own message, where HOST's system state and log since its start are kept (saved_evidence()), and how the
    NeXT came back to its Workspace for WHO's lease (recovered()). The log is read first, so it holds the failed start
    and not the NeXT's start afterwards. An EvidenceKept failure names the state and log it kept before it changed the
    Pi, so none are kept again."""
    if isinstance(failure, EvidenceKept):
        return "%s; %s" % (failure, recovered(host, who))
    return "%s; %s; %s" % (failure, saved_evidence(host, name), recovered(host, who))


def put_kernel(host, kernel, who, quiet):
    """Puts the kernel at KERNEL on HOST for WHO's lease and waits for NeXTSTEP on it, and where QUIET until NeXTSTEP is
    quiet (restart_pi()), after which the Pi has to report the commit the kernel's banner names, and returns the
    start's steps with their times.

    Raises CheckFailed before anything on HOST changes where there is no file at KERNEL, where it is a release rather
    than a test build (kernel_build.is_test_build()), whose routes every check needs, while testloop.deploy() takes a
    release, or where the Pi would not take it (testloop.require_deployable()). Raises what restart_pi() raises."""
    if not os.path.isfile(kernel):
        raise CheckFailed("there is no kernel at %s; nothing on %s changed" % (kernel, host))
    if not kernel_build.is_test_build(testloop.kernel_content(kernel)):
        raise CheckFailed("%s is a release, not a test build (%s), and every check needs a test build's routes; "
                          "nothing on %s changed" % (kernel, testloop.TEST_BUILD_COMMAND, host))
    try:
        testloop.require_deployable(host, kernel)
    except testloop.TestLoopError as refusal:
        raise CheckFailed("%s; nothing on %s changed" % (refusal, host)) from refusal
    return restart_pi(host, who, testloop.kernel_commit(kernel), quiet, kernel)


def took(steps, step, since):
    """Adds STEP, one of the STEP_ names, to STEPS with the seconds from SINCE, a time of time.monotonic(), until now,
    and returns now, from which the next step is timed."""
    now = time.monotonic()
    steps.append((step, now - since))
    return now


def steps_text(steps):
    """STEPS, a start's steps with their seconds (restart_pi()), as a start's line names them:
    `shutdown 39 s, upload 34 s, restart 21 s, Workspace 93 s, quiet 41 s`."""
    return ", ".join("%s %d s" % (step, seconds) for step, seconds in steps)


def restart_pi(host, who, commit, quiet, kernel=None):
    """Starts HOST again for WHO's lease and waits for NeXTSTEP on it: NeXTSTEP shut down from its Power panel
    (power_off()), the kernel at KERNEL put on the card where one is named (testloop.put()), the Pi restarted into the
    kernel on its card (testloop.restart()), after which it has to report COMMIT and a test build, the NeXT running
    with its Workspace on the stream of state events (wait_for_workspace()), and,
    where QUIET, until NeXTSTEP is quiet (wait_for_quiet()). Each step is noted as it begins (note()). Returns the steps
    with their seconds, as (STEP_ name, seconds) in their order, STEP_UPLOAD only with KERNEL and STEP_QUIET only where
    QUIET.

    Raises CheckFailed, after keeping HOST's system state and log since its start and bringing the NeXT back to its Workspace
    (after_failed_start()), where NeXTSTEP does not shut down from its Power panel, where the kernel does not go onto
    the card, where the Pi does not come back once NeXTSTEP is shut down or comes back with another kernel than
    COMMIT's, and where the NeXT does not run with its Workspace (wait_for_workspace()). Raises CheckFailed with the evidence kept
    (saved_evidence()) where wait_for_quiet() raises it."""
    steps = []
    since = time.monotonic()
    note("NeXTSTEP on %s shuts down from its Power panel" % host)
    try:
        power_off(host, who)
    except testloop.TestLoopError as failure:
        raise CheckFailed("NeXTSTEP on %s did not shut down: %s, and no check ran"
                          % (host, after_failed_start(host, who, START_STEP, failure))) from failure
    since = took(steps, STEP_SHUTDOWN, since)
    extend_lease(host, who)
    try:
        if kernel is not None:
            note("%s goes onto %s" % (kernel, host))
            testloop.put(host, kernel)
            since = took(steps, STEP_UPLOAD, since)
        note("%s restarts into %s" % (host, commit))
        testloop.restart(host, commit)
        since = took(steps, STEP_RESTART, since)
    except testloop.TestLoopError as failure:
        if kernel is not None:
            what = "%s did not go onto %s" % (kernel, host)
        else:
            what = "%s did not restart into %s" % (host, commit)
        raise CheckFailed("%s: %s, and no check ran"
                          % (what, after_failed_start(host, who, START_STEP, failure))) from failure
    note("%s runs %s again; NeXTSTEP starts" % (host, commit))
    try:
        wait_for_workspace(host, who)
    except testloop.TestLoopError as failure:
        raise CheckFailed("NeXTSTEP did not start on %s with %s: %s, and no check ran"
                          % (host, commit, after_failed_start(host, who, START_STEP, failure))) from failure
    since = took(steps, STEP_WORKSPACE, since)
    if quiet:
        extend_lease(host, who)
        note("NeXTSTEP on %s comes to rest" % host)
        try:
            wait_for_quiet(host)
        except CheckFailed as failure:
            raise CheckFailed("%s; %s" % (failure, saved_evidence(host, START_STEP))) from failure
        took(steps, STEP_QUIET, since)
    return steps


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
    SESSION_CHECKS fails, the text also says where HOST's system state and log since its start are kept and how the NeXT came back to its
    Workspace (after_failed_start()), so a series of starts that ends with it leaves the Pi on its Workspace."""
    extend_lease(host, who)
    try:
        if name in SESSION_CHECKS:
            return True, SESSION_CHECKS[name](host, who)
        return True, CHECKS[name](host)
    except testloop.TestLoopError as error:
        return False, "FAILED: %s" % (after_failed_start(host, who, name, error) if name in SESSION_CHECKS else error)


# The checks that need only the Pi, by their name on the command line.
CHECKS = {"network": check_network, "usb": check_usb, "cores": check_cores, "menu": check_menu, "info-lamps": check_info_lamps, "tone": check_tone,
          "admin-password": check_admin_password, "menu-keys": check_menu_keys, "drag": check_drag,
          "load": check_load, "boink": check_boink, "window": check_window, "card-hold": check_card_hold,
          "log-hold": check_log_hold,
          "listed-files": check_listed_files, "scheduler": check_scheduler}
# The checks that need the session as well, by their name on the command line: they shut NeXTSTEP down and start the
# NeXT, extend the lease between their steps and while they wait, and bring the NeXT back to its Workspace for it
# where they fail (run_check()).
SESSION_CHECKS = {"machine-roms": check_machine_roms, "restart": check_restart, "restart-sign-in": check_restart_sign_in, "address": check_address,
                  "panel-place": check_panel_place, "utcp": check_utcp, "wifi": check_wifi,
                  "arm-boost": check_arm_boost, "cpu-clock": check_cpu_clock, "terminal": check_terminal, "software-download": check_software_download,
                  "system-fetch": check_system_fetch, "first-start": check_first_start, "held-restore": check_held_restore,
                  "admin-client": check_admin_client,
                  "kiosk-stop": check_kiosk_stop, "poweroff": check_poweroff, "start-guard": check_start_guard}


def chosen_checks(names):
    """The checks NAMES asks for in the order of ALL_CHECKS, DEFAULT_CHECKS for none, or None where
    one of NAMES is not a check."""
    if not names:
        return list(DEFAULT_CHECKS)
    if any(name not in ALL_CHECKS for name in names):
        return None
    return [name for name in ALL_CHECKS if name in names]


def take_option(arguments, option, valid):
    """ARGUMENTS without OPTION and the value after it, and that value, None where ARGUMENTS do not name OPTION; or
    None in place of both where OPTION has no value after it for which VALID, a function of the value's text, is
    true, or comes more than once."""
    if option not in arguments:
        return list(arguments), None
    index = arguments.index(option)
    rest = arguments[:index] + arguments[index + 2:]
    if index + 1 >= len(arguments) or not valid(arguments[index + 1]) or option in rest:
        return None
    return rest, arguments[index + 1]


def take_kernel(arguments):
    """ARGUMENTS without KERNEL_OPTION and the FILE after it, and that FILE, None where ARGUMENTS name no kernel; or
    None in place of both where KERNEL_OPTION has no FILE after it or comes more than once (take_option())."""
    return take_option(arguments, KERNEL_OPTION, lambda text: not text.startswith("-"))


def take_starts(arguments):
    """ARGUMENTS without STARTS_OPTION and the count after it, and that count, None where ARGUMENTS name none; or None
    in place of both where STARTS_OPTION has no whole number of at least FIRST_START after it or comes more than once
    (take_option())."""
    taken = take_option(arguments, STARTS_OPTION,
                        lambda text: text.isascii() and text.isdigit() and int(text) >= FIRST_START)
    if taken is None or taken[1] is None:
        return taken
    return taken[0], int(taken[1])


def usage():
    """Prints the module's docstring and returns EXIT_USAGE."""
    print(__doc__.strip(), file=sys.stderr)
    return EXIT_USAGE


def run_checks(host, who, commit, names):
    """Runs the checks NAMES on HOST for WHO, each noted with its seconds (note()), and prints a line for each, which
    names COMMIT, the commit of the kernel HOST runs. Returns whether every one held."""
    held = True
    for name in names:
        note("%s on %s" % (name, host))
        started = time.monotonic()
        passed, text = run_check(host, who, name)
        note("%s on %s took %d s" % (name, host, time.monotonic() - started))
        held = held and passed
        print("%s %s %s: %s" % (host, commit, name, text), flush=True)
    return held


def upload_seconds_max(kernel):
    """The whole seconds the upload of the kernel at KERNEL may take: the seconds its size in bytes needs at
    UPLOAD_BYTES_PER_SECOND_MIN, rounded up, and at least UPLOAD_SECONDS_MIN."""
    return max(UPLOAD_SECONDS_MIN, math.ceil(os.path.getsize(kernel) / UPLOAD_BYTES_PER_SECOND_MIN))


def require_quick_upload(host, kernel, steps):
    """Raises CheckFailed where the upload among a start's STEPS (restart_pi()) took longer than
    upload_seconds_max(KERNEL), naming KERNEL and HOST; the Pi runs the kernel then, and no check runs on it. A start
    without an upload passes."""
    seconds = dict(steps).get(STEP_UPLOAD)
    if seconds is None:
        return
    limit = upload_seconds_max(kernel)
    if seconds > limit:
        raise CheckFailed("%s took %.1f s to go onto %s, more than the %d s an upload of its size may take; the Pi runs "
                          "it, and no check ran" % (kernel, seconds, host, limit))


def run_starts(host, who, kernel, starts, names):
    """Starts HOST STARTS times for WHO, each start followed by the checks NAMES (run_checks()), and prints a line for
    each start with its steps' seconds (steps_text()). The first start puts the kernel at KERNEL on the Pi where one is
    named (put_kernel()); every other start restarts the Pi into the kernel it runs (restart_pi()), which has to be the
    same commit after every restart. A start waits for NeXTSTEP to be quiet only where one of NAMES is in QUIET_CHECKS.
    With STARTS NO_STARTS the checks run once on the NeXT as it is.

    Returns whether every check held, and stops after the first start whose checks did not all hold. Raises
    CheckFailed where a start fails, as put_kernel() and restart_pi() raise it, and after the first start's line where
    its upload took longer than upload_seconds_max() (require_quick_upload())."""
    if starts == NO_STARTS:
        return run_checks(host, who, testloop.status(host).get("commit"), names)
    quiet = any(name in QUIET_CHECKS for name in names)
    commit = None if kernel is not None else testloop.status(host).get("commit")
    for number in range(FIRST_START, starts + 1):
        note("start %d of %d on %s" % (number, starts, host))
        extend_lease(host, who)
        if number == FIRST_START and kernel is not None:
            steps = put_kernel(host, kernel, who, quiet)
            commit = testloop.kernel_commit(kernel)
        else:
            steps = restart_pi(host, who, commit, quiet)
        print("%s %s start %d/%d: %s" % (host, commit, number, starts, steps_text(steps)), flush=True)
        require_quick_upload(host, kernel, steps)
        if not run_checks(host, who, commit, names):
            return False
    return True


def main(arguments):
    """Runs the checks ARGUMENTS name on the Pi they name (see the module's docstring), after the starts they ask for,
    and returns the exit code."""
    arguments, who = testloop.take_who(arguments)
    taken_kernel = take_kernel(arguments)
    taken_starts = take_starts(taken_kernel[0]) if taken_kernel is not None else None
    if taken_starts is None or not taken_starts[0] or testloop.WHO_OPTION in taken_starts[0]:
        return usage()
    (arguments, starts), kernel = taken_starts, taken_kernel[1]
    if starts is None:
        starts = KERNEL_STARTS if kernel is not None else NO_STARTS
    host, names = arguments[0], chosen_checks(arguments[1:])
    if names is None:
        return usage()
    try:
        testloop.require_lease(host, who)
        testloop.LEASES[host] = who
        held = run_starts(host, who, kernel, starts, names)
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

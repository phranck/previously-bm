#!/usr/bin/env python3
"""Tests a kernel on a Raspberry Pi over its admin, with nobody at the Pi.

A test build (make pi4|pi5 PRVSLY_TEST_API=1) adds a screenshot of the NeXT's
screen, keyboard and mouse input, a test card in place of the NeXT's
picture and the log to the admin (interface/admin-test/test_routes.hpp).
Every build takes a new kernel (interface/admin-kernel/kernel_routes.hpp).
With them this tool puts a new kernel on the Pi, shuts NeXTSTEP down
cleanly before every restart, and tells what the screen shows through
tests/pi/screens.py, which tests/desktop/run.py uses too.

HOST is a name or an address with an optional :PORT; the admin's port,
8810 (DEFAULT_ADMIN_PORT), is the default. The admin asks for its password. It is
PRVSLY_ADMIN_PASSWORD where that is set, or the first line of the file
PRVSLY_ADMIN_PASSWORD_FILE names. Without either it is the first line of
~/.local/share/previously/test-admin-password (DEFAULT_PASSWORD_FILE),
which holds the password the test Pis (pilock.HOSTS) take. A test that
changes a Pi's password sets it back to that one before it releases the
Pi's lease. A Pi that has no password yet, or the fleet user's, takes it
from claim.

    testloop.py status HOST
    testloop.py claim HOST --who NAME
    testloop.py screen HOST FILE.ppm --who NAME
    testloop.py key HOST USAGE --who NAME
    testloop.py mouse HOST DX DY [BUTTONS] --who NAME
    testloop.py card HOST on|off --who NAME
    testloop.py log HOST [FILE] --who NAME
    testloop.py firmware-config HOST [FILE] --who NAME
    testloop.py wait HOST SCREEN [SECONDS] --who NAME
    testloop.py shutdown HOST --who NAME
    testloop.py put HOST KERNEL --who NAME
    testloop.py deploy HOST KERNEL [--without-shutdown] --who NAME
    testloop.py run HOST [FILE.ppm] --who NAME
    testloop.py build pi4|pi5

Every command that reaches a Pi, status aside, runs only for the session
NAME and lease token in PILOCK_TOKEN that hold the Pi's lease with time left,
as tests/pi/pilock.py keeps it, and asks again before every request it sends.
Without --who it exits with EXIT_NO_WHO, and for a session or token that does
not hold the lease, a lease that ran out, or a HOST that names no test Pi (an
address does not) with EXIT_NO_LEASE, before anything reaches the Pi.
pilock.py run holds the lease for one command and gives it PILOCK_TOKEN:

    pilock.py run --who NAME --host next4 -- tests/pi/testloop.py run next4 --who NAME

For the CM4 use --host next4 with pilock.py and nextcm4.local or
nextcm4.fritz.box with the command. Only the lease is shared.

claim gives a Pi that has no password the admin password, with the claim
code a test build answers for its screen. A Pi that has a password and refuses
the admin password is taken over where it signs in with the password of the
fleet's user, the value of SUDO_NEXT in ~/.secrets (FLEET_PASSWORD_KEY), as a
Pi does whose card Raspberry Pi Imager wrote with that user: claim signs in
with it and chooses the admin password, on a release as on a test build. No
message shows either password.

card shows the test card in place of the NeXT's picture, in the middle of
a black display at a whole multiple of its size, as the Cockpit's picture
is shown, or shows the NeXT's picture again.

firmware-config prints the card's config.txt, or replaces it with the text
of FILE and reads it back; the firmware reads it at the Pi's next start.
The admin takes only a file with the prefix line a kernel install needs.

build makes a test build of the kernel for a board, with make pi4 or make
pi5, and prints its path. put copies a kernel to the card without
restarting. deploy refuses a kernel built from uncommitted changes, whose
banner names a commit ending in -dirty, before anything reaches the Pi.
run builds the kernel for the Pi at HOST, deploys it, checks that the Pi
runs exactly that build, waits for the Workspace and saves a screenshot;
it refuses a tree with uncommitted changes before it builds. Done or not, it
writes the run's artifact for the coverage gate, build/evidence/pi4.json or
pi5.json (scripts/gates/evidence.py): the commit, whether the run passed,
which of its scenarios did (SCENARIO_DEPLOY, SCENARIO_WORKSPACE,
SCENARIO_DIMENSION), and the content of each source declared for the board.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import http.client
import itertools
import json
import os
import re
import socket
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request

import pilock
import screens

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.append(os.path.join(ROOT, "scripts", "build"))
sys.path.append(os.path.join(ROOT, "scripts", "gates"))

import evidence  # noqa: E402  (scripts/gates: what a run proves for the coverage gate)
import kernel_build  # noqa: E402  (scripts/build: a kernel's banner and build, as check_card.py reads them)
import secrets_file  # noqa: E402  (scripts/build: the Mac's ~/.secrets, read without running it)

# USB HID usages of the keys this tool, tests/pi/checks.py and
# tests/desktop/run.py press. Each is the value of its PRVSLY_USAGE_ in
# core/input/usages.h where that header names the key, which
# test_the_usages_are_the_kernels in testloop_test.py compares them with.
USAGE_F10 = 0x43  # the NeXT's power key (docs/guide.md), and in the Cockpit the focus between key window and menu
USAGE_F12 = 0x45  # the Cockpit's key, which closes it wherever its focus is
USAGE_RETURN = 0x28  # Return, which opens the Cockpit's entry that is lit and presses the button with the focus
USAGE_ESCAPE = 0x29  # Escape, back in the Cockpit: from a panel to the menu, and from the menu out of it
USAGE_A = 0x04  # the letter A, which usages.h does not name, as the kernel does nothing by it
USAGE_DOWN = 0x51  # the down arrow: the Cockpit's next entry, and a list's next row
USAGE_UP = 0x52  # the up arrow: the Cockpit's entry before, and a list's row before
USAGE_RIGHT = 0x4F  # the right arrow: the next of a choice's options
USAGE_LEFT = 0x50  # the left arrow: the option before of a choice's options
USAGE_TAB = 0x2B  # the Cockpit's next control
USAGE_SPACE = 0x2C  # the Cockpit's press of the control or button with the focus
USAGE_DELETE = 0x4C  # the forward Delete key, which empties the Cockpit's entry with the focus
# The left Shift key: `0xE1`. Held with Tab, it turns the Cockpit's Tab back (kShift in interface/f12/menu_input.cpp),
# as the test API's held keys answer prvsly_key_modifiers() (boards/raspberry-pi/kernel/host_entry.cpp).
USAGE_LEFT_SHIFT = 0xE1
# The digit 1, the first key of the digits' row, which usages.h does not name either: `0x1E`. The row's keys follow it
# in the order of DIGITS_ROW (kUsageOne and kDigits in core/input/us_layout.cpp, which
# test_the_typed_keys_are_the_layouts in testloop_test.py compares them with).
USAGE_ONE = 0x1E
# The lower case letters, whose keys follow USAGE_A in this order, and the digits' row, whose keys follow USAGE_ONE in
# this order: `"1234567890"` (typing_usages()).
LETTERS = "abcdefghijklmnopqrstuvwxyz"
DIGITS_ROW = "1234567890"
# The capitals, the keys of LETTERS with Shift, in the same order.
CAPITALS = LETTERS.upper()
# The digits' row with Shift, in the order of its keys: `"!@#$%^&*()"` (kShiftedDigits in core/input/us_layout.cpp).
SHIFTED_DIGITS_ROW = "!@#$%^&*()"
# The US keyboard's symbol keys outside the digits' row as (character without Shift, character with Shift, USB HID
# usage), from minus at `0x2D` to slash at `0x38` (kSymbols in core/input/us_layout.cpp, which
# test_the_typed_keys_are_the_layouts in testloop_test.py compares them with).
SYMBOL_KEYS = (("-", "_", 0x2D), ("=", "+", 0x2E), ("[", "{", 0x2F), ("]", "}", 0x30), ("\\", "|", 0x31),
               (";", ":", 0x33), ("'", '"', 0x34), ("`", "~", 0x35), (",", "<", 0x36), (".", ">", 0x37),
               ("/", "?", 0x38))

# The Cockpit's entries, by their place from the top (kEntries in
# interface/f12/menu_structure.cpp, which test_the_entries_are_the_menus in
# testloop_test.py compares them with). A menu opened with no entry lit
# lights Info at the first Down (downs_to()), and Return opens the entry lit
# (keys_to_open()). Cooling and eMMC-Memory are optional. A separator
# adds pixels to the mockup but never takes a key press.
ENTRY_INFO = 0
ENTRY_ADMINISTRATION = 1
ENTRY_COOLING = 2
ENTRY_DISKS = 3
ENTRY_DISPLAY = 4
ENTRY_EMMC = 5
ENTRY_KEYBOARD_MOUSE = 6
ENTRY_MACHINE = 7
ENTRY_NETWORK = 8
ENTRY_SOUND = 9
ENTRY_STARTUP = 10
ENTRY_RESTART_NEXT = 11
ENTRY_RESTART_PREVIOUSLY = 12
ENTRY_POWER_OFF = 13
ENTRY_HIDE = 14
# The desktop has neither optional row. Pi checks set these from the
# current boot's test status before generating keys or click positions.
menu_fan = False
menu_emmc = False
# The models /api/status names that have a fan connector, exactly as it names
# them: the Pi 5 and the Compute Module 5 (prvsly_fan_connector() in
# boards/raspberry-pi/kernel/host_entry.cpp, ShownBoardName() in
# boards/raspberry-pi/kernel/shown_board_name.hpp). The Pi 500 and the CM5
# Lite have none, so a name is compared whole rather than by its start.
FAN_CONNECTOR_MODELS = ("Raspberry Pi 5", "Raspberry Pi CM5")
# The Tabs from the Administration panel's first control, Activate Web UI, to
# its entry New Password, in the order Tab walks the panel's controls
# (FocusableOf() in interface/f12/menu_input.cpp, kRemoteControl and
# kAdminPassword in interface/f12/menu_structure.cpp): past Activate Web UI,
# Show Address at Start and UTCP, `3`. Return in New Password goes on to Repeat
# Password, and one Tab from there to Set Password....
TABS_TO_NEW_PASSWORD = 3
# The Tabs from the Administration panel's first control to its switch UTCP,
# in the same order: past Activate Web UI and Show Address at Start, `2`.
# Space there turns the switch, which takes effect at once.
TABS_TO_UTCP = 2
# The Tabs from the Network panel's first control, its connection, to its
# entry Name, in the order Tab walks the panel's controls (FocusableOf() in
# interface/f12/menu_input.cpp, kNetworkGroups in
# interface/f12/menu_structure.cpp): past the connection and the list of
# networks, `2`. The address above them is a reading, which takes no focus,
# and the time zone stands after the Wi-Fi group. Return in Name goes on to
# Country, Return there to Password, and one Tab from Password to Scan.
TABS_TO_WIFI_NAME = 2
# The Tabs from the Sound panel's first control, its volume, to each of its
# buttons, in the order Tab walks the panel's controls (FocusableOf() in
# interface/f12/menu_input.hpp, kSoundGroups and kSoundButtons in
# interface/f12/menu_structure.cpp): past the volume and the output to Play
# NeXT Tone, `2`, and one more to Play Test Tone, `3`. The output playing now
# is a reading, which takes no focus.
TABS_TO_NEXT_TONE = 2
TABS_TO_TEST_TONE = 3

# Each Pi by the start of the model name /api/status gives: its RASPPI
# (Circle's Config.mk) and the kernel file its firmware loads
# (card/config.txt). board() compares the start, so the Pi 500, which
# names itself `Raspberry Pi 500`, takes the Pi 5's kernel, as its firmware
# does under `[pi5]`.
BOARDS = {
    "Raspberry Pi 5": ("5", "previously-pi5.img"),
    "Raspberry Pi 4": ("4", "previously-pi4.img"),
}
# What a board's name is made of before its RASPPI, as make names its target
# and its folder: "pi" (PRVSLY_BOARDS in scripts/build/libraries.mk).
BOARD_PREFIX = "pi"
# The folder of the tree that every build writes into (/build/ in .gitignore).
BUILD_FOLDER = "build"
# The file the run command saves the Workspace's screenshot into where it is
# given none: build/screen.ppm of the tree, whatever folder the run starts in,
# so the screenshot never lands in the tree's root or beside the caller.
SCREENSHOT_FILE = os.path.join(ROOT, BUILD_FOLDER, "screen.ppm")
# How a test build is made, as a refusal of a kernel that is not one names it.
TEST_BUILD_COMMAND = "make pi4|pi5 PRVSLY_TEST_API=1"

# The line the kernel logs once the NeXT switched itself off (kSwitchedOffLine
# in emulator/previous/machine/previous_run.cpp), which tests/pi/dialogwatch.py
# looks for.
SWITCHED_OFF = "the NeXT switched itself off"
# What the log says when the admin switched the NeXT off at once, without
# NeXTSTEP shutting down, which leaves its disks as a power cut does
# (kSwitchedOffNowLine in emulator/previous/machine/previous_run.cpp).
SWITCHED_OFF_AT_ONCE = "the NeXT is switched off at once, as asked"
# The field of /api/status that tells whether the NeXT runs: true from its
# start until it switches itself off, is switched off or halts, false
# otherwise (EmulatorRoutes::WriteStatus() in
# interface/admin-emulator/emulator_routes.cpp).
RUNNING_FIELD = "running"
# What every start of the Pi writes into its log, in the line of its banner:
# the log's source name and the banner's first word (pi_kernel.cpp), as in
# `prvsly: Previously 0.2.0 (abc1234, Previous r1858)`.
START_BANNER_MARK = "prvsly: Previously "
# The admin's route that downloads the older log, the file the kernel renames
# the log to once it is full (kEntryLogOlder in
# interface/admin-listed-files/listed_files.hpp); it needs a session. Without
# an older log the admin answers 404 with REASON_FILE_UNAVAILABLE
# (kReasonListedFileUnavailable in
# interface/admin-listed-files/listed_file_routes.hpp).
OLDER_LOG_ROUTE = "/api/file/log-older"
REASON_FILE_UNAVAILABLE = "file.unavailable"

# The longest a request waits for one read or write on its connection, in
# seconds: `20`, unless the caller gives another (UPLOAD_TIMEOUT_SECONDS).
HTTP_TIMEOUT_SECONDS = 20
# The longest one attempt of a request may take until its whole answer is
# in, in seconds: `120`, over twice the 48 s a Pi 4 has taken for a screenshot
# (tests/pi/dialogwatch.py). An answer that keeps coming a few bytes at a
# time never waits HTTP_TIMEOUT_SECONDS for one read, so only this ends it.
ANSWER_DEADLINE_SECONDS = 120
# The bytes of an answer read at a time, at most: `65536`. ANSWER_DEADLINE_SECONDS
# is checked between two reads.
READ_PIECE_BYTES = 64 * 1024
# The longest resolving a Pi's name may take, in seconds: `10`. The resolver
# itself has no timeout, so a name it never answers for counts as a failed
# connection after this.
RESOLVE_TIMEOUT_SECONDS = 10
# A request that is safe to repeat is sent again when its connection fails
# (a Pi that is starting or restarting resets some), after a pause that
# doubles from the first to the longest, for up to RETRY_SECONDS.
RETRY_SECONDS = 60
RETRY_PAUSE_FIRST_SECONDS = 0.3
RETRY_PAUSE_LONGEST_SECONDS = 5
# Ids for the key and mouse endpoints, which make a repeated request
# harmless (interface/test-api/testapi.hpp). Each run starts somewhere else, so it
# never repeats the id a Pi last saw from the run before.
REQUEST_ID_LIMIT = 2 ** 31
# The longest the request that carries a kernel waits for one read or write,
# in seconds: `60`. Its answer comes once the card has the whole kernel and the
# admin has read it back and put it in place.
UPLOAD_TIMEOUT_SECONDS = 60
# The admin's route that installs a kernel sent as the body of one request,
# which a release has as well (interface/admin-kernel/kernel_routes.hpp).
KERNEL_ROUTE = "/api/kernel"
# Where a test build's admin answers the claim code its screen shows, without
# a session (interface/admin-test/test_routes.hpp).
CLAIM_CODE_ROUTE = "/api/test/claim-code"
# The member of CLAIM_CODE_ROUTE's answer that holds the code, a text of
# digits (kKeyCode in interface/admin-test/test_routes.cpp).
CLAIM_CODE_MEMBER = "code"
# The reason CLAIM_CODE_ROUTE gives while the screen shows no code
# (kReasonNoClaimCode in interface/admin-test/test_routes.cpp).
REASON_NO_CLAIM_CODE = "test.no-claim-code"
# The test build's route that removes the admin's password file under every name a replacement leaves, with a session
# (kPathRemovePassword in interface/admin-test/test_routes.cpp). The admin reads the file at each request, so the Pi
# has no password from that moment and shows the claim code of its last start.
REMOVE_PASSWORD_ROUTE = "/api/test/remove-password"
# How long claim_code() waits for a code to show, in seconds: `5`. The admin
# shows the code of a Pi without a password at its next look, once every
# second (kClaimCodeLookSeconds in boards/raspberry-pi/admin/admin_task.hpp),
# so a Pi that lost its password a moment ago shows one within a second.
CLAIM_CODE_WAIT_SECONDS = 5
# How often claim_code() asks again while no code shows, in seconds: `0.2`,
# a fifth of the admin's look.
CLAIM_CODE_POLL_SECONDS = 0.2
# A test build's route for the card's firmware settings, config.txt: GET
# answers the file, POST replaces it whole with its body, which the admin
# takes only with the prefix line a kernel install needs
# (interface/admin-test/test_routes.hpp).
FIRMWARE_CONFIG_ROUTE = "/api/test/firmware-config"
# The admin's structured state of the kernel, Previous and the NeXT, which
# every build answers while its utcp setting is on
# (interface/admin-utcp/system_routes.hpp).
SYSTEM_STATE_ROUTE = "/api/test/system-state"
# The member of the structured state that holds Previous's state
# (WriteState() in interface/admin-utcp/system_routes.cpp), and in it whether
# the NeXT runs, switched on; how often it has started; and the dialog it
# waits in: NO_DIALOG while none waits, SWITCHED_OFF_DIALOG once it is
# switched off (DialogName() in emulator/previous/machine/state.cpp).
PREVIOUS_MEMBER = "previous"
RUNNING_MEMBER = "running"
STARTS_MEMBER = "starts"
DIALOG_MEMBER = "dialog"
NO_DIALOG = "none"
SWITCHED_OFF_DIALOG = "switched_off"
# The member of Previous's state that says whether a request of the admin's waits for the emulator's next tick
# (prvsly_next_pending_requests() in emulator/previous/machine/next_machine.h), such as the disk the NeXT boots: true
# while one waits, and every native action under /api/test/ is refused with `previous_busy` until it is taken.
PENDING_REQUESTS_MEMBER = "pending_requests"
# The member of Previous's state that names what NeXTSTEP shows, in the
# structured state and in every state event of tests/pi/events.py alike
# (ScreenName() in core/next/next_screen.cpp): WORKSPACE_SCREEN where the
# Workspace is the active application, its menu's title bar at the top
# left, POWER_PANEL_SCREEN where NeXTSTEP's Power panel shows, and `other`
# for anything else, and also while the NeXT does not run or waits in a
# dialog of Previous's. The emulator looks once a second, and every change
# of the run or its dialog sets it back to `other`.
SCREEN_MEMBER = "screen"
WORKSPACE_SCREEN = "workspace"
POWER_PANEL_SCREEN = "power_panel"
# The members of the answer to a native Previous action under /api/test/
# (WriteAction() in interface/admin-utcp/system_routes.cpp): whether Previous
# took the request, and the reason it did not, such as `previous_busy`.
ACCEPTED_MEMBER = "accepted"
REASON_MEMBER = "reason"
# The member of the structured state that names the NeXTdimension's i860,
# null while no board is active, and in it whether the i860 is halted
# (WriteDimensionMember() in interface/admin-utcp/system_state.cpp).
DIMENSION_MEMBER = "dimension"
HALTED_MEMBER = "halted"
# The scenarios of run, as the coverage gate's declarations name them
# (scripts/gates/coverage_exempt.txt): the test build taken by the admin and
# the Pi restarted into it, NeXTSTEP up to its Workspace, and the
# NeXTdimension's i860 running at the Workspace.
SCENARIO_DEPLOY = "deploy"
SCENARIO_WORKSPACE = "workspace"
SCENARIO_DIMENSION = "dimension"
# The key endpoint's pressed= values (kKeyReleased, kKeyPressed and kKeyTapped
# in interface/test-api/testapi.cpp): `0` lets the key go, `1` presses it and
# keeps it down until a request lets it go, and `2` presses it and lets it go
# in one request.
KEY_RELEASED = 0
KEY_PRESSED = 1
KEY_TAPPED = 2
# The least time from the start of one screenshot of a wait to the start of the
# next, in seconds: `2`. A screenshot of 2.8 MB took 5.7 s on next4 and 3.5 s on
# next5 (2026-11-17), so the next one starts as soon as the one before is in.
POLL_SECONDS = 2
# How often a wait for the status or the structured state asks again, in
# seconds: `0.2`. Either answer took under 0.1 s on next4 and next5
# (2026-11-17), so a wait learns of a change within about a fifth of a second.
STATUS_POLL_SECONDS = 0.2
# A screenshot is 2.8 MB, and a slow
# emulator takes minutes to show the Power panel. It may also lose a press
# of the power key, so the key is pressed again this often while the
# Workspace shows with no panel in front of it.
PANEL_WAIT_SECONDS = 300
POWER_KEY_REPEAT_SECONDS = 30
SHUTDOWN_WAIT_SECONDS = 180
# The Cockpit closes at the next round of its loop, once a display refresh.
MENU_CLOSE_SECONDS = 10
RESTART_WAIT_SECONDS = 120
WORKSPACE_WAIT_SECONDS = 300
# The admin's status, which every build answers and which names the boot the
# Pi runs (kPathStatus in interface/admin-frame/machine_routes.cpp).
STATUS_ROUTE = "/api/status"
# The admin's route that restarts the Pi once its answer is out, which every
# build has (kPathReboot in interface/admin-frame/machine_routes.cpp).
REBOOT_ROUTE = "/api/reboot"


# A Pi's name can resolve to more than one address, some of them old: the
# router and mDNS keep a lease the Pi no longer has, and a connection waits
# the whole HTTP_TIMEOUT_SECONDS on each address that does not answer. So a
# name is reached at the first of its addresses that takes a connection
# within CONNECT_PROBE_SECONDS, and that address is kept for the requests
# after until a connection to it fails.
CONNECT_PROBE_SECONDS = 2
# The admin's port where the host names none: 8810, which the Pi's admin
# listens on (kAdminPort in core/network/web_address.hpp).
DEFAULT_ADMIN_PORT = 8810
# Where the admin's password is read from: the variable holds it, or the file
# the second names holds it on its first line (admin_password()).
PASSWORD_VARIABLE = "PRVSLY_ADMIN_PASSWORD"
PASSWORD_FILE_VARIABLE = "PRVSLY_ADMIN_PASSWORD_FILE"
# The file that holds the password the test Pis (pilock.HOSTS) take, on its
# first line: `~/.local/share/previously/test-admin-password`. admin_password()
# reads it where neither variable is set, so every session signs in with the
# same password without being told where it is.
DEFAULT_PASSWORD_FILE = os.path.join(os.path.expanduser("~"), ".local", "share", "previously", "test-admin-password")
# The Mac's secrets file, which holds the fleet user's password: `~/.secrets` (scripts/build/secrets_file.py).
SECRETS_FILE = secrets_file.SECRETS_FILE
# The key of SECRETS_FILE whose value is the password of the fleet's user, the user Raspberry Pi Imager is given for
# the cards of the test Pis: `SUDO_NEXT`. A card written with a user starts with that user's password as the admin's
# (PrepareFirstStartPassword() in boards/raspberry-pi/admin/first_start_card.hpp), and take_over() signs in with it.
FLEET_PASSWORD_KEY = "SUDO_NEXT"
# The name of the cookie that holds a session (interface/admin-http/cookie.cpp).
SESSION_COOKIE_FIELD = "Set-Cookie"
# The admin's route of the session, which every build has (kPathSession in
# interface/admin-frame/frame.cpp): GET says whether the machine has a
# password and whether the request's session holds (SIGNED_IN_MEMBER), and
# POST signs in with the password its body names. Neither needs a session.
SESSION_ROUTE = "/api/session"
# The admin's route that signs out (kPathSessionEnd in interface/admin-frame/frame.cpp): POST ends the session the
# request carries (AccessRoutes::SignOut() in interface/admin-frame/access_routes.cpp), and every Terminal it opened.
SESSION_END_ROUTE = "/api/session/end"
# The member of GET SESSION_ROUTE's answer that says whether the session the
# request carries holds, true or false (kKeySignedIn in
# interface/admin-frame/access_routes.cpp).
SIGNED_IN_MEMBER = "signed_in"
# The member of GET SESSION_ROUTE's answer that says whether the machine has a
# password, true or false, which the admin reads from the card at each request
# (kKeyClaimed in interface/admin-frame/access_routes.cpp).
CLAIMED_MEMBER = "claimed"
# The admin's route that chooses the password (kPathPassword in
# interface/admin-frame/frame.cpp): with the claim code on a machine without
# one, and with a session on a machine that has one, which then ends every
# session and hands out a new one (AccessRoutes::ChoosePassword() in
# interface/admin-frame/access_routes.cpp).
PASSWORD_ROUTE = "/api/password"
# The reason the admin gives a request that needs a session it has not
# (kReasonPasswordRequired in interface/admin-frame/reasons.hpp).
REASON_PASSWORD_REQUIRED = "password.required"
# The reason it gives a sign-in with another password than the machine's
# (kReasonPasswordRefused there), which it counts against the source.
REASON_PASSWORD_REFUSED = "password.refused"
# The reason it gives every sign-in from a source that guessed wrong too often,
# for the rest of the window it counts over (kReasonTooManyAttempts there and
# kWrongWindowSeconds in interface/admin-access/attempts.hpp). It counts none of
# them as another attempt.
REASON_TOO_MANY_ATTEMPTS = "password.too-many-attempts"
JSON_HEADERS = {"Content-Type": "application/json"}
# Each host as the requests were given it, to the (address, port) it answers
# at (answering_address()); empty at the start.
ANSWERING = {}
# Each host as the requests were given it, to the Cookie header of the session
# the admin gave this run; empty at the start. A restart ends the sessions.
SESSIONS = {}
# Each host as the requests were given it, to the admin password a check has
# given it for the time being, which session() signs in with in place of
# admin_password(); empty at the start, and empty again once the check has set
# the Pi's own password back (tests/pi/checks.py admin-password).
PASSWORDS = {}
# Each host main() acts on, to the name of the session whose lease every
# request to it needs (require_lease()); empty at the start, and for a caller
# that imports this module and holds no lease, such as tests/pi/dialogwatch.py.
LEASES = {}
# Each host a check reaches a Pi by other than the one it was given, such as the name the Pi takes for a while or the
# address it had, to the host it stands for (leased_host()); empty at the start. A request to such a host needs the
# lease of the Pi it stands for, and signs in with the password a check has given that Pi (PASSWORDS). The check
# removes its entries again once it has no use for them (tests/pi/first_start.py).
ALIASES = {}
# Each host a check names by a label of its own to the (address, port) it reaches the Pi at, which addresses() gives
# without asking the resolver, so a Pi whose name the router no longer answers for is still reached; empty at the start.
# The address stays in this table, in memory, and in no message.
FIXED_ADDRESSES = {}
# Each host as the requests were given it, to the AnswerRecord that every attempt of a request to it is added to
# (exchange()); empty at the start, so nothing is recorded until a check sets one, as the wifi check does
# (tests/pi/checks.py check_wifi()).
RECORDS = {}

# The option that names the session a command acts for, the NAME it holds the
# Pi's lease under in tests/pi/pilock.py.
WHO_OPTION = "--who"
# The exit codes of main(), which pilock.py run passes on. EXIT_OK: the
# command did what it should, `0`.
EXIT_OK = 0
# A step did not do what it should (TestLoopError), and the message on stderr
# says which: `1`.
EXIT_FAILED = 1
# The command line names no command this tool knows, or the wrong arguments
# for it; the usage is printed: `2`.
EXIT_USAGE = 2
# A command that reaches a Pi names no session with WHO_OPTION; nothing was
# sent to the Pi: `6`, apart from pilock.py's own codes `3` to `5`.
EXIT_NO_WHO = 6
# The session WHO_OPTION names does not hold the Pi's lease with time left, or
# HOST names no test Pi; nothing more was sent to the Pi: `7`.
EXIT_NO_LEASE = 7


class TestLoopError(Exception):
    """A step that did not do what it should, with a message for people."""


class NoAnswer(TestLoopError):
    """A request that got no answer: its connection failed, or the Pi was
    silent for its timeout. An HTTP error is an answer and not this."""


class Refused(TestLoopError):
    """A request the admin answered with an HTTP error. STATUS is the
    answer's status code, such as `404`. REASON is the name the admin gives
    it (interface/admin-frame/reasons.hpp), None where the body names none."""

    def __init__(self, method, path, status, body):
        super().__init__("%s %s: %d %s" % (method, path, status, body))
        self.status = status
        try:
            self.reason = json.loads(body).get("reason")
        except (ValueError, AttributeError):
            self.reason = None


class NoLease(Exception):
    """A command, or one request of it, refused because its session does not
    hold the Pi's lease (require_lease()). EXIT_CODE is what main() exits
    with: EXIT_NO_WHO or EXIT_NO_LEASE.

    It is not a TestLoopError, so the waits that take a TestLoopError for a
    Pi that does not answer yet (wait_for_screen(), deploy()) pass it on
    instead of asking the Pi again."""

    def __init__(self, exit_code, message):
        super().__init__(message)
        self.exit_code = exit_code


_request_ids = itertools.count(int(time.time() * 1000))


def next_request_id():
    """A new id for a key or mouse request."""
    return next(_request_ids) % REQUEST_ID_LIMIT


def sleep_rest(started, interval):
    """Sleeps for what is left of INTERVAL seconds since STARTED, a time of
    time.monotonic(), and not at all where INTERVAL has passed already. A
    wait whose request takes longer than its interval asks again at once."""
    left = interval - (time.monotonic() - started)
    if left > 0:
        time.sleep(left)


def split_port(host):
    """HOST, a name or an address with an optional :PORT, as its name and its
    port, DEFAULT_ADMIN_PORT where it names none. An IPv6 address, which holds
    more than one colon, names no port."""
    name, _, port = host.rpartition(":") if host.count(":") == 1 else (host, "", "")
    return name, int(port) if port else DEFAULT_ADMIN_PORT


def resolve(name, port):
    """What socket.getaddrinfo() gives for NAME and PORT, asked in a thread of
    its own so the caller waits at most RESOLVE_TIMEOUT_SECONDS. Raises
    OSError when the resolver fails or does not answer in time. A thread
    left waiting ends once the resolver answers, and as a daemon thread it
    does not keep the program from exiting."""
    found = []

    def look_up():
        """Asks the resolver and keeps its answer or its OSError in FOUND."""
        try:
            found.append(socket.getaddrinfo(name, port, type=socket.SOCK_STREAM))
        except OSError as error:
            found.append(error)

    resolver = threading.Thread(target=look_up, name="resolve %s" % name, daemon=True)
    resolver.start()
    resolver.join(RESOLVE_TIMEOUT_SECONDS)
    if not found:
        raise OSError("%s did not resolve within %s s" % (name, RESOLVE_TIMEOUT_SECONDS))
    if isinstance(found[0], OSError):
        raise found[0]
    return found[0]


def addresses(host):
    """The (address, port) pairs HOST, a name or an address with an optional
    :PORT, resolves to, in the order the resolver gives them; the one
    FIXED_ADDRESSES names for HOST, without asking the resolver. Raises
    OSError if it resolves to none or not within RESOLVE_TIMEOUT_SECONDS."""
    if host in FIXED_ADDRESSES:
        return [FIXED_ADDRESSES[host]]
    name, port = split_port(host)
    return [info[4][:2] for info in resolve(name, port)]


# How an attempt of a request ended, in the record of its answers (AnswerAttempt.end()): OUTCOME_COMPLETE where the
# whole answer came; OUTCOME_REFUSED_FORMAT, with the status, where the admin refused the request; and
# OUTCOME_FAILED_FORMAT, with the error's type and text, where anything else ended it, such as an answer cut short
# (`IncompleteRead`), a reset, or a read that waited past its timeout.
OUTCOME_COMPLETE = "complete"
OUTCOME_REFUSED_FORMAT = "refused %d"
OUTCOME_FAILED_FORMAT = "%s: %s"
# How one piece of a body stands in the record of an attempt that did not complete (AnswerAttempt.lines()): the
# bytes of the body in so far, and the seconds since the attempt began when the piece came.
PIECE_FORMAT = "%d@%.3f"


class AnswerAttempt:
    """One attempt of a request, and how its answer came: when its head was in, the bytes the head promised, every
    piece of the body with the time it came, and how the attempt ended (OUTCOME_COMPLETE and the formats beside it).

    The route is kept without its query, which holds the key a key request presses, so a record never shows what
    was typed, a password included. The times are seconds on the monotonic clock."""

    def __init__(self, method, path):
        """An attempt of METHOD on PATH that begins now, with no head, no piece and no outcome yet."""
        self.method = method
        self.route = path.partition("?")[0]
        self.started = time.monotonic()
        # The seconds from the start to the head; None until the head is in (headed()), and for a refused request.
        self.head_seconds = None
        # The bytes the head promised (Content-Length); None where it promised none, and until it is in.
        self.expected = None
        # The bytes of the body in so far; `0` at the start.
        self.received = 0
        # Each piece as it came: (the bytes in so far, the seconds since the start); empty at the start.
        self.pieces = []
        # How the attempt ended, and the seconds from its start to then; None while it runs.
        self.outcome = None
        self.ended_seconds = None

    def seconds(self):
        """The seconds since the attempt began."""
        return time.monotonic() - self.started

    def headed(self, expected):
        """Notes that the head is in now, and the bytes EXPECTED it promised, None for none."""
        self.head_seconds = self.seconds()
        self.expected = expected

    def piece(self, size):
        """Notes that a piece of SIZE bytes of the body came now."""
        self.received += size
        self.pieces.append((self.received, self.seconds()))

    def end(self, outcome):
        """Notes that the attempt ended now with OUTCOME (OUTCOME_COMPLETE or one of the formats beside it)."""
        self.outcome = outcome
        self.ended_seconds = self.seconds()

    def cut(self):
        """Whether the head came and the attempt ended before its whole body did; False while it runs."""
        return self.head_seconds is not None and self.outcome not in (None, OUTCOME_COMPLETE)

    def longest_wait(self):
        """The longest the body waited between the head and a piece or between two pieces, as (seconds, the bytes in
        before the wait); (0, 0) where the head never came or no piece did."""
        if self.head_seconds is None:
            return 0.0, 0
        longest, before = 0.0, 0
        last_seconds, last_bytes = self.head_seconds, 0
        for received, seconds in self.pieces:
            if seconds - last_seconds > longest:
                longest, before = seconds - last_seconds, last_bytes
            last_seconds, last_bytes = seconds, received
        return longest, before

    def tail_seconds(self):
        """The seconds from the last piece, or from the head where no piece came, to the end; None while the attempt
        runs or where no head came. It is how long the client waited after its last byte, not how long the admin
        waited: a Pi's socket still sends what it queued after the admin ends the connection, so the cause of a cut
        is the Pi's log line for it (kCutBefore in interface/admin-frame/request_log.cpp)."""
        if self.ended_seconds is None or self.head_seconds is None:
            return None
        return self.ended_seconds - (self.pieces[-1][1] if self.pieces else self.head_seconds)

    def lines(self, since):
        """The attempt in the record's text, SINCE being the monotonic time the record began: one line with when it
        began, the method and route, how it ended, the bytes in of those promised, the head's time, the longest wait
        and the time from the last piece to the end. An attempt that was cut short (cut()) adds a line with every
        piece (PIECE_FORMAT), which says where the body stopped."""
        longest, before = self.longest_wait()
        tail = self.tail_seconds()
        text = ["+%.3f s %s %s: %s; %d of %s bytes in %d pieces; head after %s; longest wait %.3f s after byte %d; "
                "end %s after the last piece; %s in all"
                % (self.started - since, self.method, self.route, self.outcome or "still running", self.received,
                   "?" if self.expected is None else self.expected, len(self.pieces),
                   "-" if self.head_seconds is None else "%.3f s" % self.head_seconds, longest, before,
                   "-" if tail is None else "%.3f s" % tail,
                   "-" if self.ended_seconds is None else "%.3f s" % self.ended_seconds)]
        if self.cut():
            text.append("    pieces (bytes in so far@seconds): "
                        + " ".join(PIECE_FORMAT % piece for piece in self.pieces))
        return text


class AnswerRecord:
    """Every attempt of the requests to one host, in the order they began (exchange()), as a check keeps it in
    RECORDS to find where and how answers stall or end early."""

    def __init__(self):
        """A record that begins now and holds no attempt."""
        self.started = time.monotonic()
        self.attempts = []

    def begin(self, method, path):
        """A new attempt of METHOD on PATH (AnswerAttempt), added to the record."""
        attempt = AnswerAttempt(method, path)
        self.attempts.append(attempt)
        return attempt

    def text(self):
        """The record as text, one attempt after the other (AnswerAttempt.lines()), each line ending in a line end."""
        return "".join(line + "\n" for attempt in self.attempts for line in attempt.lines(self.started))

    def summary(self):
        """The record in one clause: how many attempts it holds and how many were cut short, the longest wait of a
        body, and the route whose attempts took the most seconds in all, with those seconds and their count."""
        cut = sum(1 for attempt in self.attempts if attempt.cut())
        longest = max((attempt.longest_wait()[0] for attempt in self.attempts), default=0.0)
        routes = {}
        for attempt in self.attempts:
            seconds, count = routes.get(attempt.route, (0.0, 0))
            routes[attempt.route] = (seconds + (attempt.ended_seconds or 0.0), count + 1)
        busiest = max(routes.items(), key=lambda item: item[1][0], default=None)
        return ("%d request attempts, %d cut short, the longest wait of a body %.1f s%s"
                % (len(self.attempts), cut, longest,
                   "" if busiest is None else ", the most time on %s: %.1f s in %d attempts"
                   % (busiest[0], busiest[1][0], busiest[1][1])))


def read_answer(response, deadline, seconds, attempt):
    """The whole body of RESPONSE, an http.client.HTTPResponse, read
    READ_PIECE_BYTES at most at a time, each piece in one read of the
    connection, and each noted in ATTEMPT (AnswerAttempt) with the head before
    them. Raises TimeoutError once the monotonic time DEADLINE, SECONDS
    after the request began, passes before the body is in, and
    http.client.IncompleteRead where the connection ends before the
    Content-Length the answer gave."""
    expected = response.headers.get("Content-Length")
    attempt.headed(None if expected is None else int(expected))
    pieces = []
    while True:
        if time.monotonic() > deadline:
            raise TimeoutError("the answer was not in within %s s" % seconds)
        piece = response.read1(READ_PIECE_BYTES)
        if not piece:
            break
        attempt.piece(len(piece))
        pieces.append(piece)
    body = b"".join(pieces)
    if expected is not None and len(body) < int(expected):
        raise http.client.IncompleteRead(body, int(expected) - len(body))
    return body


def leased_host(host):
    """The host whose Pi's lease a request to HOST needs: the host HOST stands for where ALIASES names one, and HOST
    itself otherwise."""
    return ALIASES.get(host, host)


def require_lease(host, who):
    """Raises NoLease unless WHO and PILOCK_TOKEN hold the lease of HOST with
    time left. The exit code is EXIT_NO_WHO without WHO, and EXIT_NO_LEASE for
    a host outside pilock.HOSTS, an expired lease, or a name or token mismatch.
    A host in ALIASES needs the lease of the Pi it stands for (leased_host())."""
    if who is None:
        raise NoLease(EXIT_NO_WHO, "a command that reaches %s needs %s NAME, the session that holds its lease "
                                   "in tests/pi/pilock.py; nothing was sent" % (host, WHO_OPTION))
    name = pilock.pi_name(split_port(leased_host(host))[0])
    if name is None:
        raise NoLease(EXIT_NO_LEASE, "%s names none of the test Pis tests/pi/pilock.py leases (%s); name the Pi "
                                     "by one of them; nothing was sent" % (host, ", ".join(pilock.HOSTS)))
    token = os.environ.get(pilock.TOKEN_VARIABLE)
    if not pilock.lease_matches(pilock.LOCK_ROOT, name, who, token):
        holding = pilock.holder(pilock.LOCK_ROOT, name)
        raise NoLease(EXIT_NO_LEASE, "%s does not hold the lease of %s (%s): acquire it with tests/pi/pilock.py "
                                     "first; nothing was sent"
                      % (who, name, "held by %s" % holding if holding else "nobody holds it with time left"))


def answering_address(host):
    """HOST as the (address, port) of its first address that takes a
    connection within CONNECT_PROBE_SECONDS, looked up once and kept in
    ANSWERING. Check a command's lease even on a cache hit, including for
    streams opened outside exchange(). Raises OSError if no address answers."""
    owner = leased_host(host)
    if owner in LEASES:
        require_lease(host, LEASES[owner])
    if host not in ANSWERING:
        for address, port in addresses(host):
            try:
                with socket.create_connection((address, port), timeout=CONNECT_PROBE_SECONDS):
                    pass
            except OSError:
                continue
            ANSWERING[host] = (address, port)
            break
        else:
            raise OSError("no address of %s takes a connection" % host)
    return ANSWERING[host]


def answering(host):
    """HOST as the "address:port" of the address it answers at
    (answering_address()), an IPv6 address in brackets. Raises OSError if
    none answers."""
    address, port = answering_address(host)
    return ("[%s]:%d" if ":" in address else "%s:%d") % (address, port)


def exchange(host, path, data=None, method="GET", timeout=None, repeatable=None, headers=None, answer_seconds=None):
    """Sends one request to the admin on HOST and returns the body and the
    header fields of the answer.

    POST requests say they come from the admin's own page (Origin), which the
    admin asks for on anything that changes the Pi. A REPEATABLE request
    (every GET unless told otherwise) is sent again when its connection
    fails, for up to RETRY_SECONDS; an HTTP error is never repeated. Every
    attempt ends: its name resolves within RESOLVE_TIMEOUT_SECONDS, no read
    or write waits longer than TIMEOUT seconds (HTTP_TIMEOUT_SECONDS where
    None), and the whole answer is in within ANSWER_SECONDS
    (ANSWER_DEADLINE_SECONDS where None), or the attempt counts as a failed
    connection, as an answer cut short does.
    Raises Refused on an HTTP error, and NoAnswer on a failed connection once
    the request is not, or no longer, repeated. HOST is reached at the
    address of it that answers (answering()). HEADERS are sent besides.
    Where main() acts on HOST for a session (LEASES, or the host HOST stands
    for in ALIASES), every attempt first checks that the session still holds
    the Pi's lease, and raises NoLease before anything reaches HOST when not.
    Where a check keeps a record of
    HOST's answers (RECORDS), every attempt is added to it with the timing of
    its head and of each piece of its body, and how it ended.
    """
    if repeatable is None:
        repeatable = method == "GET"
    if answer_seconds is None:
        answer_seconds = ANSWER_DEADLINE_SECONDS
    deadline = time.monotonic() + RETRY_SECONDS
    pause = RETRY_PAUSE_FIRST_SECONDS
    while True:
        answer_deadline = time.monotonic() + answer_seconds
        attempt = RECORDS[host].begin(method, path) if host in RECORDS else AnswerAttempt(method, path)
        try:
            address = answering(host)
            sent = dict(headers or {})
            if method == "POST":
                sent["Origin"] = "http://" + address
            call = urllib.request.Request("http://%s%s" % (address, path), data=data, method=method, headers=sent)
            with urllib.request.urlopen(call, timeout=HTTP_TIMEOUT_SECONDS if timeout is None else timeout) as response:
                body = read_answer(response, answer_deadline, answer_seconds, attempt)
                attempt.end(OUTCOME_COMPLETE)
                return body, response.headers
        except urllib.error.HTTPError as error:
            attempt.end(OUTCOME_REFUSED_FORMAT % error.code)
            with error:
                body = error.read().decode("utf-8", "replace").strip()
            raise Refused(method, path, error.code, body)
        except (urllib.error.URLError, OSError, http.client.HTTPException) as error:
            attempt.end(OUTCOME_FAILED_FORMAT % (type(error).__name__, error))
            # The address kept may be one the Pi no longer has. An answer cut
            # short (IncompleteRead) is no answer either, as a reset is not.
            ANSWERING.pop(host, None)
            if not repeatable or time.monotonic() + pause > deadline:
                raise NoAnswer("%s %s: %s" % (method, path, error))
            time.sleep(pause)
            pause = min(pause * 2, RETRY_PAUSE_LONGEST_SECONDS)


def admin_password():
    """The admin password of the Pis: PRVSLY_ADMIN_PASSWORD, or the first
    line of the file PRVSLY_ADMIN_PASSWORD_FILE names, or, where neither
    variable is set, the first line of DEFAULT_PASSWORD_FILE. Raises
    TestLoopError where none gives one, and OSError where the file the
    variable names cannot be read."""
    password = os.environ.get(PASSWORD_VARIABLE)
    path = os.environ.get(PASSWORD_FILE_VARIABLE)
    if not path and os.path.isfile(DEFAULT_PASSWORD_FILE):
        path = DEFAULT_PASSWORD_FILE
    if not password and path:
        with open(path, encoding="utf-8") as password_file:
            password = password_file.readline().rstrip("\r\n")
    if not password:
        raise TestLoopError("set %s, or %s to a file that holds it, to the admin password of the Pis, or write it "
                            "into %s" % (PASSWORD_VARIABLE, PASSWORD_FILE_VARIABLE, DEFAULT_PASSWORD_FILE))
    return password


def handed_session(host, fields):
    """The session the answer from HOST with the header FIELDS hands out, as
    a Cookie header. Raises TestLoopError if the answer hands out none."""
    cookie = fields.get(SESSION_COOKIE_FIELD)
    if not cookie:
        raise TestLoopError("%s gave no session" % host)
    return cookie.split(";")[0]


def keep_session(host, fields):
    """Remembers the session an answer from HOST hands out (handed_session())
    in SESSIONS, and returns it as a Cookie header."""
    SESSIONS[host] = handed_session(host, fields)
    return SESSIONS[host]


def sign_in(host, password):
    """Signs in to HOST's admin with PASSWORD (SESSION_ROUTE) and returns the
    new session as a Cookie header, without keeping it in SESSIONS. Raises
    Refused where the admin refuses PASSWORD, with REASON_PASSWORD_REFUSED,
    which it counts against this Mac."""
    _, fields = exchange(host, SESSION_ROUTE, json.dumps({"password": password}).encode("utf-8"), "POST",
                         repeatable=True, headers=JSON_HEADERS)
    return handed_session(host, fields)


def password_refused(host, password):
    """Whether HOST's admin refuses to sign in with PASSWORD
    (REASON_PASSWORD_REFUSED), False where it signs in, whose session is not
    kept. Raises Refused for any other refusal."""
    try:
        sign_in(host, password)
    except Refused as refused:
        if refused.reason != REASON_PASSWORD_REFUSED:
            raise
        return True
    return False


def signed_in(host, cookie):
    """Whether the session COOKIE, a Cookie header, still holds on HOST, as
    GET SESSION_ROUTE answers it in SIGNED_IN_MEMBER; a session the admin has
    ended or never handed out does not."""
    body, _ = exchange(host, SESSION_ROUTE, headers={"Cookie": cookie})
    return json.loads(body).get(SIGNED_IN_MEMBER) is True


def choose_password(host, cookie, password):
    """Gives HOST's admin PASSWORD as its new password for the session COOKIE,
    a Cookie header (PASSWORD_ROUTE), and returns the session the admin hands
    out with it, as a Cookie header. The admin ends every session first, so
    the request is sent once: a repeat would carry a session that ended.
    Raises Refused where the admin refuses it."""
    _, fields = exchange(host, PASSWORD_ROUTE, json.dumps({"password": password}).encode("utf-8"), "POST",
                         repeatable=False, headers=dict(JSON_HEADERS, Cookie=cookie))
    return handed_session(host, fields)


def session(host):
    """The Cookie header of HOST's session, signing in the first time with
    the password a check has given HOST, or the host it stands for in ALIASES,
    for the time being (PASSWORDS), or else with the admin password
    (admin_password()). Raises Refused where
    the admin refuses the password; it is not tried twice, since the admin
    locks a source out that guesses wrong too often."""
    if host not in SESSIONS:
        SESSIONS[host] = another_session(host)
    return SESSIONS[host]


def claimed(host):
    """Whether HOST's admin has a password, as GET SESSION_ROUTE answers it in
    CLAIMED_MEMBER without a session. The admin reads it from the card, so it
    is false as soon as the password file is gone, before any restart."""
    body, _ = exchange(host, SESSION_ROUTE)
    return json.loads(body).get(CLAIMED_MEMBER) is True


def claim_code(host):
    """The claim code HOST's screen shows while its admin has no password, as
    a test build answers it at CLAIM_CODE_ROUTE in CLAIM_CODE_MEMBER without a
    session. Each start draws one, and a claim spends it until the next
    start. The admin shows the code only at its next look, so while HOST
    answers REASON_NO_CLAIM_CODE it is asked again every
    CLAIM_CODE_POLL_SECONDS, up to CLAIM_CODE_WAIT_SECONDS from the call.
    Raises Refused where HOST still shows none then, or refuses for another
    reason."""
    deadline = time.monotonic() + CLAIM_CODE_WAIT_SECONDS
    while True:
        try:
            body, _ = exchange(host, CLAIM_CODE_ROUTE)
            return json.loads(body)[CLAIM_CODE_MEMBER]
        except Refused as refused:
            if refused.reason != REASON_NO_CLAIM_CODE or time.monotonic() >= deadline:
                raise
        time.sleep(CLAIM_CODE_POLL_SECONDS)


def another_session(host):
    """A new session on HOST as a Cookie header, signed in with the password session() signs in with, and not kept in
    SESSIONS, so that ending it leaves session() signed in. Raises Refused where the admin refuses the password."""
    return sign_in(host, PASSWORDS.get(leased_host(host)) or admin_password())


def sign_out(host, cookie):
    """Ends the session COOKIE, a Cookie header, on HOST (SESSION_END_ROUTE). The request is sent once, since the
    session it carries ends with it."""
    exchange(host, SESSION_END_ROUTE, b"", "POST", repeatable=False, headers={"Cookie": cookie})


def claim(host):
    """Gives HOST the admin password if it has none yet, and signs in with it.
    Returns True if it was given now, False if HOST already had one.

    A Pi without a password takes one only with the claim code its screen
    shows. A test build answers that code at CLAIM_CODE_ROUTE, so the test
    loop reads it there as somebody at the screen would (claim_code())."""
    if claimed(host):
        return False
    password_body = json.dumps({"password": admin_password(), "code": claim_code(host)}).encode("utf-8")
    _, fields = exchange(host, PASSWORD_ROUTE, password_body, "POST", headers=JSON_HEADERS)
    keep_session(host, fields)
    return True


def fleet_password():
    """The password of the fleet's user: the value of FLEET_PASSWORD_KEY in SECRETS_FILE
    (secrets_file.read_secrets()). Raises TestLoopError where the file cannot be read or does not set the key, with a
    message that names the key and never a value."""
    try:
        return secrets_file.read_secrets((FLEET_PASSWORD_KEY,), SECRETS_FILE)[FLEET_PASSWORD_KEY]
    except secrets_file.SecretError as error:
        raise TestLoopError("the fleet user's password cannot be read: %s" % error) from error


def take_over(host):
    """Gives HOST, whose admin has a password, the admin password where it refuses that one and signs in with the
    fleet user's (fleet_password()), as a Pi does whose card Raspberry Pi Imager wrote with that user: signs in with
    the fleet user's password, chooses the admin password with that session (choose_password()) and keeps the session
    the admin hands out. No claim code is asked for, so a release is taken over as a test build is.

    Returns True where HOST was taken over, and False, with nothing changed, where it signs in with the admin password
    already. Raises TestLoopError where HOST refuses both passwords, which its admin counts as two wrong ones from this
    Mac (REASON_PASSWORD_REFUSED), or where the fleet user's password cannot be read, after the one wrong sign-in; and
    Refused for any other refusal."""
    if not password_refused(host, admin_password()):
        return False
    try:
        cookie = sign_in(host, fleet_password())
    except Refused as refused:
        if refused.reason != REASON_PASSWORD_REFUSED:
            raise
        raise TestLoopError("%s signs in with neither the admin password nor the fleet user's (%s in %s); its admin "
                            "counted both as wrong passwords from this Mac"
                            % (host, FLEET_PASSWORD_KEY, SECRETS_FILE)) from refused
    SESSIONS[host] = choose_password(host, cookie, admin_password())
    return True


def request(host, path, data=None, method="GET", timeout=None, repeatable=None, answer_seconds=None):
    """Sends one request to the admin on HOST, signed in, and returns the
    body (exchange() says how it is sent, when it is repeated and how long
    its answer may take).

    A Pi that restarted has forgotten the session, which its answer says
    (REASON_PASSWORD_REQUIRED); the request signs in again and is sent once
    more then.
    """
    for signed_in_before in (True, False):
        try:
            return exchange(host, path, data, method, timeout, repeatable, {"Cookie": session(host)},
                            answer_seconds)[0]
        except Refused as refused:
            if refused.reason != REASON_PASSWORD_REQUIRED or not signed_in_before:
                raise
            SESSIONS.pop(host, None)


def status(host):
    """The admin's /api/status as a dict (STATUS_ROUTE)."""
    global menu_fan, menu_emmc
    facts = json.loads(request(host, STATUS_ROUTE))
    menu_fan = fan_connector(facts.get("model"))
    menu_emmc = facts.get("emmc_mounted") is True
    return facts


def status_once(host):
    """HOST's status as status() gives it, from a single attempt, or None
    where that attempt gets no answer or a refusal, as while the Pi restarts.
    It is not sent again, so a wait that asks every STATUS_POLL_SECONDS learns
    of the Pi's answer at its next ask rather than after a retry's pause."""
    try:
        return json.loads(request(host, STATUS_ROUTE, repeatable=False))
    except TestLoopError:
        return None


def system_state(host):
    """The admin's structured state on HOST (SYSTEM_STATE_ROUTE) as a dict:
    the kernel, Previous and its dialog, the display, the latest reading of
    the counters the NeXT's speed is measured by, whether the Cockpit shows,
    the disk the NeXT starts from and the drives."""
    return json.loads(request(host, SYSTEM_STATE_ROUTE))


def next_switched_off(state):
    """Whether the structured STATE says the NeXT is switched off: it does not
    run, and Previous shows that it is switched off (SWITCHED_OFF_DIALOG),
    whether NeXTSTEP switched it off or the admin did at once."""
    previous = state.get(PREVIOUS_MEMBER, {})
    return previous.get(RUNNING_MEMBER) is False and previous.get(DIALOG_MEMBER) == SWITCHED_OFF_DIALOG


def next_running(state):
    """Whether the structured STATE says the NeXT runs, switched on
    (RUNNING_MEMBER)."""
    return state.get(PREVIOUS_MEMBER, {}).get(RUNNING_MEMBER) is True


def requests_taken(state):
    """Whether the structured STATE says no request of the admin's waits for the emulator (PENDING_REQUESTS_MEMBER),
    so the settings it asked for are in previous.cfg and Previous takes a native action again."""
    return state.get(PREVIOUS_MEMBER, {}).get(PENDING_REQUESTS_MEMBER) is False


def nextstep_shut_down(host):
    """Whether NeXTSTEP on HOST is shut down cleanly, so that its next start
    checks no disk: the structured state says the NeXT is switched off
    (next_switched_off()), and the log's last switch-off is NeXTSTEP's own
    (SWITCHED_OFF) rather than the admin's at once (SWITCHED_OFF_AT_ONCE),
    which the state does not tell apart. False where the admin refuses the
    state, with its utcp setting off, or the log, as a release does, since
    NeXTSTEP may be up then."""
    try:
        if not next_switched_off(system_state(host)):
            return False
        log = read_log(host)
    except Refused:
        return False
    return log.rfind(SWITCHED_OFF) > log.rfind(SWITCHED_OFF_AT_ONCE)


def native_action(host, route):
    """Asks HOST's admin for the native Previous action at ROUTE that takes
    no input, such as /api/test/restart-next, once: a request that loses its
    connection is not sent again, as the action may have been taken. The
    request is a POST with an empty body, because the admin refuses any body
    for such an action, `{}` included, as request.unreadable (NoInput() in
    interface/admin-utcp/json_response.hpp). Returns
    (accepted, reason): whether Previous took the request, a claim of no more
    than that, and the reason the admin gives where it did not, None where it
    did or gives none."""
    answer = json.loads(request(host, route, b"", "POST"))
    return answer.get(ACCEPTED_MEMBER) is True, answer.get(REASON_MEMBER)


def require_test_build(host):
    """Raises TestLoopError unless HOST runs a test build."""
    if not status(host).get("test_build"):
        raise TestLoopError("%s does not run a test build (%s)" % (host, TEST_BUILD_COMMAND))


def screenshot(host):
    """The NeXT's screen on HOST as a binary PPM."""
    return request(host, SCREEN_ROUTE)


# The admin's screenshot route: without a query the NeXT's screen, with
# CUBE_SCREEN_QUERY the cube's own display beside a NeXTdimension
# (interface/admin-test/test_routes.hpp).
SCREEN_ROUTE = "/api/test/screen"

# The query that asks SCREEN_ROUTE for the cube's own display, slot 0.
CUBE_SCREEN_QUERY = "?slot=0"


def cube_screenshot(host):
    """The cube's own display on HOST as a binary PPM, while a NeXTdimension
    shows its picture and the board copies the cube's display beside it;
    the admin answers 503 until the copy has a picture."""
    return request(host, SCREEN_ROUTE + CUBE_SCREEN_QUERY)


def shows(host, name):
    """True if HOST's screen shows the screens.json entry NAME."""
    return screens.shows(screenshot(host), name)


def wait_for_screen(host, name, seconds):
    """Waits until HOST's screen shows the screens.json entry NAME.

    Returns the screenshot that showed it; raises TestLoopError after
    SECONDS. A Pi that is restarting and does not answer counts as not
    showing it yet. A screenshot starts POLL_SECONDS after the one before
    started, or at once where that one took longer (sleep_rest()).
    """
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        started = time.monotonic()
        try:
            ppm = screenshot(host)
            if screens.shows(ppm, name):
                return ppm
        except TestLoopError:
            pass
        sleep_rest(started, POLL_SECONDS)
    raise TestLoopError("%s did not show %s within %d s" % (host, name, seconds))


def downs_to(entry, fan_connector=None, emmc=None):
    """The Down presses that light the Cockpit's entry ENTRY (ENTRY_DISKS
    and the like) in a menu opened with no entry lit (MenuInput::Open() in
    interface/f12/menu_input.cpp): one more than its row, as the first
    lights Info (MenuInput::MenuKey() there). Skip the optional rows
    absent from this boot and refuse to address a hidden panel."""
    fan = menu_fan if fan_connector is None else fan_connector
    embedded = menu_emmc if emmc is None else emmc
    hidden = [row for row, shown in ((ENTRY_COOLING, fan), (ENTRY_EMMC, embedded)) if not shown]
    if entry in hidden:
        raise TestLoopError("the Cockpit does not show entry %d on this boot" % entry)
    return entry + 1 - sum(row < entry for row in hidden)


def menu_entry_middle(entry, fan_connector=None, emmc=None):
    """The center of a visible command, preserving the mockup's gaps between groups."""
    row = downs_to(entry, fan_connector, emmc) - 1
    return screens.menu_entry_middle(entry, omitted=entry - row)


def fan_connector(model):
    """Whether the Pi called MODEL in /api/status has a fan connector, so its
    Cockpit shows Cooling... (FAN_CONNECTOR_MODELS)."""
    return model in FAN_CONNECTOR_MODELS


def keys_to_open(entry, fan_connector=None, emmc=None):
    """The keys, as USB HID usages in the order they are pressed, that open
    the Cockpit's entry ENTRY (ENTRY_DISKS and the like) in a menu opened
    with no entry lit: the Downs that light it (downs_to(), with
    FAN_CONNECTOR, False by default) and Return, which opens a panel with the
    focus on its first control (MenuInput::OpenLit() in
    interface/f12/menu_input.cpp), asks the question of an entry that
    restarts or powers off, and closes the menu for Hide."""
    return [USAGE_DOWN] * downs_to(entry, fan_connector, emmc) + [USAGE_RETURN]


def typed_keys(text):
    """The keys that type TEXT on a US keyboard, one key a character, in
    order, as the Cockpit reads them in its U.S. layout (KeyboardTyping in
    core/input/keyboard_layout.hpp): a (usage, shift) pair for each, SHIFT True
    where Shift is held with the key. A letter's key follows USAGE_A in the
    order of LETTERS, a capital's is the same key with Shift (CAPITALS); a
    digit's follows USAGE_ONE in the order of DIGITS_ROW, and the character
    above it (SHIFTED_DIGITS_ROW) is the same key with Shift; a space is
    USAGE_SPACE; a symbol is its key of SYMBOL_KEYS, with Shift for the
    character above. Raises TestLoopError for any other character, which no
    key of the layout types."""
    keys = []
    for character in text:
        if character in LETTERS:
            keys.append((USAGE_A + LETTERS.index(character), False))
        elif character in CAPITALS:
            keys.append((USAGE_A + CAPITALS.index(character), True))
        elif character == " ":
            keys.append((USAGE_SPACE, False))
        elif character in DIGITS_ROW:
            keys.append((USAGE_ONE + DIGITS_ROW.index(character), False))
        elif character in SHIFTED_DIGITS_ROW:
            keys.append((USAGE_ONE + SHIFTED_DIGITS_ROW.index(character), True))
        else:
            symbol = next((each for each in SYMBOL_KEYS if character in each[:2]), None)
            if symbol is None:
                raise TestLoopError("%r is typed by no key of a US keyboard" % character)
            keys.append((symbol[2], character == symbol[1]))
    return keys


def typing_usages(text):
    """The usages of the keys that type TEXT on a US keyboard without Shift
    (typed_keys()), in order. Raises TestLoopError for a character that takes
    Shift and for one that no key types."""
    usages = []
    for character, (usage, shift) in zip(text, typed_keys(text)):
        if shift:
            raise TestLoopError("%r takes Shift, which these keys leave out" % character)
        usages.append(usage)
    return usages


def type_text(host, text):
    """Types TEXT on HOST with the keys typed_keys() gives, each one alone
    (key()) or with Shift held (key_with_shift()). Raises TestLoopError before
    the first key where a character has no key."""
    for usage, shift in typed_keys(text):
        if shift:
            key_with_shift(host, usage)
        else:
            key(host, usage)


def key(host, usage, pressed=KEY_TAPPED):
    """Changes the key with USB HID USAGE on HOST as PRESSED says: KEY_TAPPED,
    the default, presses and releases it in one request, so a late second
    request can't leave it down for the menu to repeat; KEY_PRESSED keeps it
    down and KEY_RELEASED lets it go."""
    request(host, "/api/test/key?usage=%d&pressed=%d&id=%d"
            % (usage, pressed, next_request_id()), b"", "POST", repeatable=True)


def key_with_shift(host, usage):
    """Presses and releases the key with USB HID USAGE on HOST while the left
    Shift key (USAGE_LEFT_SHIFT) is held, and lets Shift go afterwards, also
    where the key's request fails (key())."""
    key(host, USAGE_LEFT_SHIFT, KEY_PRESSED)
    try:
        key(host, usage)
    finally:
        key(host, USAGE_LEFT_SHIFT, KEY_RELEASED)


def mouse(host, dx, dy, buttons):
    """Moves HOST's mouse by DX, DY and holds BUTTONS (bit 0 left, 1 right,
    2 middle) until the next call."""
    request(host, "/api/test/mouse?dx=%d&dy=%d&buttons=%d&id=%d"
            % (dx, dy, buttons, next_request_id()), b"", "POST", repeatable=True)


def card(host, shown):
    """Shows the test card in place of the NeXT's picture on HOST if SHOWN,
    else the NeXT's picture again. Sending it twice does no harm."""
    request(host, "/api/test/card?show=%d" % (1 if shown else 0), b"", "POST", repeatable=True)


def read_log(host):
    """The log on HOST's SD card (enable_logging=file in cmdline.txt)."""
    return request(host, "/api/test/log").decode("utf-8", "replace")


def read_older_log(host):
    """The older log on HOST's SD card, the file the kernel renames the log to
    once it is full (kLogFileLimitBytes in
    boards/raspberry-pi/log/log_device.hpp), through the admin's route for it
    (OLDER_LOG_ROUTE, which needs the session). "" where the Pi has none, as
    the admin answers it with REASON_FILE_UNAVAILABLE before the first
    rotation; any other refusal is raised."""
    try:
        return request(host, OLDER_LOG_ROUTE).decode("utf-8", "replace")
    except Refused as refused:
        if refused.reason != REASON_FILE_UNAVAILABLE:
            raise
        return ""


def firmware_config(host):
    """The card's firmware settings on HOST, config.txt, as the firmware reads
    them at its next start (FIRMWARE_CONFIG_ROUTE)."""
    return request(host, FIRMWARE_CONFIG_ROUTE).decode("utf-8")


def replace_firmware_config(host, text):
    """Replaces HOST's config.txt with TEXT, which the firmware reads at the
    Pi's next start, and reads it back. Sending TEXT again writes the same
    file, so a request whose answer got lost is repeated. Raises Refused where
    the admin refuses TEXT, and TestLoopError where the file read back is not
    TEXT."""
    request(host, FIRMWARE_CONFIG_ROUTE, text.encode("utf-8"), "POST", repeatable=True)
    if firmware_config(host) != text:
        raise TestLoopError("%s holds another config.txt than the one sent" % host)


def source_string(relative, name, root=ROOT):
    """The text of the C++ string constant NAME, written `NAME = "TEXT"`, in the file RELATIVE to ROOT, so a check
    looks for the line the code writes rather than a copy of it; None where the file defines no such constant, or
    only one with a quote or a backslash in its text. Raises OSError where the file cannot be read."""
    with open(os.path.join(root, relative), encoding="utf-8") as source:
        found = re.search(r"\b%s = \"([^\"\\]*)\"" % re.escape(name), source.read())
    return None if found is None else found.group(1)


def text_since_start(current, older):
    """The text of the logs CURRENT, the file the kernel writes now, and OLDER,
    the file before it ("" for none), from the line of the last start's banner
    (START_BANNER_MARK) on.

    The kernel renames the file once it is full and begins an empty one, so
    CURRENT may hold no banner of the start that is running. Then the text is
    the older file from its last banner on, followed by all of CURRENT.
    Raises TestLoopError where neither holds a banner."""
    for text, rest in ((current, ""), (older, current)):
        mark = text.rfind(START_BANNER_MARK)
        if mark >= 0:
            return text[text.rfind("\n", 0, mark) + 1:] + rest
    raise TestLoopError('neither log holds the banner of a start ("%s")' % START_BANNER_MARK)


def log_since_start(host):
    """The text of HOST's log from the line of the last start's banner on
    (text_since_start()). The older log is read only where the current one
    holds no banner. Raises TestLoopError where neither holds one."""
    current = read_log(host)
    older = "" if START_BANNER_MARK in current else read_older_log(host)
    return text_since_start(current, older)


def runs(host):
    """True while the NeXT on HOST runs, False once it has switched itself
    off, as /api/status tells in RUNNING_FIELD. The status is asked rather
    than the log, whose file the Pi starts anew once it is full
    (kLogFileLimitBytes in boards/raspberry-pi/log/log_device.hpp). Raises
    TestLoopError where the status does not tell."""
    running = status(host).get(RUNNING_FIELD)
    if not isinstance(running, bool):
        raise TestLoopError("the status of %s does not tell whether the NeXT runs (%s)" % (host, RUNNING_FIELD))
    return running


def shows_workspace(host):
    """True if HOST's screen shows the Workspace with nothing in front of
    it, False also if HOST does not answer."""
    try:
        return shows(host, "workspace")
    except TestLoopError:
        return False


def open_power_panel(host):
    """Presses the power key on HOST until the screen shows the Power panel.

    The key is pressed again every POWER_KEY_REPEAT_SECONDS, but only while
    the screen shows the Workspace with nothing in front of it and the
    NeXT still runs (runs()): a panel that is coming up is left to come,
    and on a NeXT that is off or starting the power key switches it on or
    off. Returns True once the panel shows, False if the NeXT switched
    itself off; raises TestLoopError after PANEL_WAIT_SECONDS.
    """
    deadline = time.monotonic() + PANEL_WAIT_SECONDS
    key(host, USAGE_F10)
    while True:
        try:
            wait_for_screen(host, "power_panel",
                            min(POWER_KEY_REPEAT_SECONDS, deadline - time.monotonic()))
            return True
        except TestLoopError:
            pass
        if not runs(host):
            return False
        if time.monotonic() >= deadline:
            raise TestLoopError("%s showed no Power panel within %d s" % (host, PANEL_WAIT_SECONDS))
        if shows_workspace(host):
            key(host, USAGE_F10)


def close_f12_menu(host):
    """Closes the Cockpit on HOST if it shows: while it is open every key
    goes to it, the power key too, and the screen shows its picture rather
    than the Workspace. Raises TestLoopError if it still shows after
    MENU_CLOSE_SECONDS. Each look starts POLL_SECONDS after the one before
    started, or at once where that one took longer (sleep_rest())."""
    if not shows(host, "f12_menu"):
        return
    key(host, USAGE_F12)
    deadline = time.monotonic() + MENU_CLOSE_SECONDS
    while True:
        started = time.monotonic()
        if not shows(host, "f12_menu"):
            return
        if started >= deadline:
            raise TestLoopError("%s still showed the Cockpit after %d s" % (host, MENU_CLOSE_SECONDS))
        sleep_rest(started, POLL_SECONDS)


def shutdown(host):
    """Shuts NeXTSTEP down on HOST the way a person does: the power key,
    then Return on the Power panel, which is checked on the screen first so
    that Return never lands in another window. An open Cockpit is closed
    first, and a Power panel already open is confirmed without pressing the
    power key again. Returns once the NeXT no longer runs (runs(), asked
    every STATUS_POLL_SECONDS). A NeXT that does not run at the start gets no
    key at all, and Return is not pressed if it switched itself off before
    the panel showed, as a key switches it on again."""
    require_test_build(host)
    if not runs(host):
        return
    close_f12_menu(host)
    if not shows(host, "power_panel") and not open_power_panel(host):
        return
    key(host, USAGE_RETURN)
    deadline = time.monotonic() + SHUTDOWN_WAIT_SECONDS
    while time.monotonic() < deadline:
        if not runs(host):
            return
        time.sleep(STATUS_POLL_SECONDS)
    raise TestLoopError("NeXTSTEP on %s did not switch itself off within %d s"
                        % (host, SHUTDOWN_WAIT_SECONDS))


def board(model):
    """RASPPI and the kernel file name of the Pi called MODEL in /api/status."""
    # Current and older CM4 status names. Match exactly to exclude the CM4S.
    if model in ("Raspberry Pi CM4", "Compute Module 4"):
        return BOARDS["Raspberry Pi 4"]
    for name, value in BOARDS.items():
        if model.startswith(name):
            return value
    raise TestLoopError("no kernel for a %s" % model)


def put(host, kernel_path):
    """Copies the file at KERNEL_PATH to HOST's SD card in place of the
    kernel its firmware loads, as the body of one request."""
    # Repeatable: a kernel sent again begins afresh, and the admin drops the
    # one a failed connection left unfinished (interface/admin-kernel/kernel_upload.hpp).
    request(host, KERNEL_ROUTE, kernel_content(kernel_path), "POST", UPLOAD_TIMEOUT_SECONDS, repeatable=True)


def kernel_content(kernel_path):
    """The bytes of the kernel's file at KERNEL_PATH."""
    with open(kernel_path, "rb") as kernel_file:
        return kernel_file.read()


def kernel_commit(kernel_path):
    """The commit the kernel at KERNEL_PATH was built from, as its banner
    names it and /api/status reports it once the kernel runs; None for a
    file that carries no banner (kernel_build.banner_commit())."""
    return kernel_build.banner_commit(kernel_content(kernel_path))


def refuse_dirty_kernel(kernel_path):
    """Raises TestLoopError, naming the banner, if the kernel at KERNEL_PATH
    was built from uncommitted changes (kernel_build.dirty_banner()): no
    check needs such a kernel, and the commit it reports would not say what
    it holds."""
    banner = kernel_build.dirty_banner(kernel_content(kernel_path))
    if banner:
        raise TestLoopError('%s carries the banner "%s", a build of uncommitted changes: commit them and build '
                            "again, it is not deployed" % (kernel_path, banner))


def require_deployable(host, kernel_path):
    """Raises TestLoopError where deploy() would refuse the kernel at
    KERNEL_PATH for HOST: one built from uncommitted changes
    (refuse_dirty_kernel()), which is refused before anything reaches HOST,
    and a file not named as the kernel HOST's firmware loads (BOARDS, by the
    model /api/status names). Nothing but that status request reaches HOST,
    so a caller can ask before it changes anything on the Pi."""
    refuse_dirty_kernel(kernel_path)
    _, expected_name = board(status(host).get("model", ""))
    if os.path.basename(kernel_path) != expected_name:
        raise TestLoopError("%s loads %s, not %s: the kernel's file has to carry that name"
                            % (host, expected_name, os.path.basename(kernel_path)))


def deploy(host, kernel_path, expected_git=None, without_shutdown=False):
    """Puts the kernel at KERNEL_PATH on HOST's SD card and restarts into it.

    A kernel deploy would not take (require_deployable()) is refused before
    anything changes on HOST. NeXTSTEP is shut
    down first, unless WITHOUT_SHUTDOWN, which the first test build on a Pi
    still running a release needs; where NeXTSTEP is not shut down cleanly
    then (nextstep_shut_down()), a line says that its next start checks the
    disk.
    restart_into() then puts the kernel on the card and restarts the Pi, and
    returns the status of the restarted Pi, which with EXPECTED_GIT has to
    report that version and a test build.
    """
    require_deployable(host, kernel_path)
    if not without_shutdown:
        shutdown(host)
    elif not nextstep_shut_down(host):
        print("NeXTSTEP is not shut down: its next start checks the disk.")
    return restart_into(host, kernel_path, expected_git)


def restart_into(host, kernel_path, expected_git=None):
    """Puts the kernel at KERNEL_PATH on HOST's SD card and restarts HOST
    into it (restart()), NeXTSTEP left as it is, which deploy() shuts down
    first. Returns what restart() returns and raises what it raises."""
    put(host, kernel_path)
    return restart(host, expected_git)


def wait_for_new_boot(host, boot_before):
    """Waits until HOST's status names a boot other than BOOT_BEFORE, the one
    it named before a restart, as the admin's page tells a restart, and
    returns that status.

    The status is asked every STATUS_POLL_SECONDS, a single attempt each
    (status_once()), so the old boot, which the admin still answers with for
    a moment while the emulator writes the disk images out, is passed over
    and the new one is seen at the first ask after it. Raises TestLoopError
    where HOST did not come back within RESTART_WAIT_SECONDS.
    """
    deadline = time.monotonic() + RESTART_WAIT_SECONDS
    while time.monotonic() < deadline:
        after = status_once(host)
        if after is not None and after.get("boot") not in (None, boot_before):
            return after
        time.sleep(STATUS_POLL_SECONDS)
    raise TestLoopError("%s did not come back within %d s" % (host, RESTART_WAIT_SECONDS))


def restart(host, expected_git=None):
    """Restarts HOST into the kernel its firmware loads, NeXTSTEP left as it
    is, as restart_into() does after it put a kernel on the card and as a
    series of starts does for every start after its first.

    The Pi counts as restarted once its status names a boot other than the
    one it named just before the restart (wait_for_new_boot()), whether or
    not the reboot request was answered. With EXPECTED_GIT the Pi must then
    also report that version and a test build, or the firmware started
    another kernel.
    Returns the status of the restarted Pi. Raises TestLoopError where HOST
    did not come back within RESTART_WAIT_SECONDS, or came back with another
    kernel than EXPECTED_GIT.
    """
    boot_before = status(host).get("boot")
    try:
        request(host, REBOOT_ROUTE, b"", "POST")
    except NoAnswer as error:
        # A Pi can restart before its reply reaches us; its boot below
        # tells whether it did.
        print("%s: waiting for the restart." % error)
    after = wait_for_new_boot(host, boot_before)
    if expected_git is not None and (after.get("commit") != expected_git or not after.get("test_build")):
        raise TestLoopError("%s restarted into %s (test build: %s), not the test build %s"
                            % (host, after.get("commit"), after.get("test_build"), expected_git))
    return after


def tree_commit():
    """This tree's commit as scripts/build/version.py gives it."""
    return subprocess.run(["python3", "scripts/build/version.py", "--commit"], cwd=ROOT, check=True,
                          capture_output=True, text=True).stdout.strip()


def board_name(raspi):
    """The name make and build/ give the board with RASPPI: pi4 or pi5
    (PRVSLY_BOARDS in scripts/build/libraries.mk)."""
    return BOARD_PREFIX + raspi


def build_folder(raspi):
    """The folder a build for RASPPI writes its kernel into: build/pi4 or
    build/pi5 (B in scripts/build/kernel.mk), a test build's and a
    release's alike."""
    return os.path.join(ROOT, BUILD_FOLDER, board_name(raspi))


def build_test_kernel(raspi):
    """Builds the kernel for RASPPI as a test build, with this tree's make.

    Returns its path and the commit it reports in /api/status. A tree with
    uncommitted changes is refused before anything is built, as deploy()
    would refuse its kernel.
    """
    git = tree_commit()
    if kernel_build.is_dirty(git):
        raise TestLoopError("this tree is %s, with uncommitted changes: commit them first, a kernel built "
                            "from them is not deployed" % git)
    subprocess.run(["make", "-j%d" % (os.cpu_count() or 1), board_name(raspi), "PRVSLY_TEST_API=1",
                    "PRVSLY_COMMIT=" + git], cwd=ROOT, check=True)
    name = next(kernel for number, kernel in BOARDS.values() if number == raspi)
    return os.path.join(build_folder(raspi), name), git


def save(path, data):
    """Writes DATA to PATH, and first makes PATH's folder where it is missing,
    such as build/ in a tree that was never built."""
    folder = os.path.dirname(path)
    if folder:
        os.makedirs(folder, exist_ok=True)
    with open(path, "wb") as output:
        output.write(data)


def run_claim(host, rest):
    """The claim command: gives HOST the admin password where it has none yet (claim()) or has the fleet user's
    (take_over()), and says which it was, or that HOST has the admin password already."""
    if claim(host):
        print("%s has the admin password now." % host)
    elif take_over(host):
        print("%s had the fleet user's password and has the admin password now." % host)
    else:
        print("%s has the admin password already." % host)


def run_log(host, rest):
    """The log command: HOST's log into the file REST names, or to stdout."""
    text = read_log(host)
    if rest:
        save(rest[0], text.encode("utf-8"))
    else:
        sys.stdout.write(text)


def run_firmware_config(host, rest):
    """The firmware-config command: prints HOST's config.txt, or replaces it
    with the text of the file REST names (replace_firmware_config())."""
    if not rest:
        sys.stdout.write(firmware_config(host))
        return
    with open(rest[0], encoding="utf-8") as config_file:
        replace_firmware_config(host, config_file.read())
    print("%s reads the new config.txt at its next start." % host)


def run_deploy(host, rest):
    """The deploy command: the kernel REST names onto HOST, shut down first
    unless REST also holds --without-shutdown."""
    after = deploy(host, rest[0], without_shutdown="--without-shutdown" in rest[1:])
    print("%s runs %s (%s)" % (host, after.get("commit"), "test build" if after.get("test_build") else "release"))


def dimension_runs(state):
    """Whether STATE, the admin's structured state as system_state() gives
    it, shows a NeXTdimension whose i860 runs: True where its
    DIMENSION_MEMBER is an object whose HALTED_MEMBER is false, False
    otherwise, a state without a board included."""
    board_state = state.get(DIMENSION_MEMBER)
    return isinstance(board_state, dict) and board_state.get(HALTED_MEMBER) is False


def run_run(host, rest):
    """The run command: builds a test kernel for HOST's board, deploys it,
    waits for the Workspace and saves the screenshot into the file REST
    names, or SCREENSHOT_FILE.

    Once the kernel is built, the run writes its artifact for the coverage
    gate whether or not it gets through (evidence.record()): the scenarios it
    passed, and the content of the sources declared for the board in the
    commit it built."""
    raspi, _ = board(status(host).get("model", ""))
    kernel_path, git = build_test_kernel(raspi)
    test = board_name(raspi)
    built = evidence.committed_blobs(evidence.declared_for(test, evidence.read_declarations()), git, ROOT)
    passed = []
    try:
        after = deploy(host, kernel_path, expected_git=git)
        passed.append(SCENARIO_DEPLOY)
        print("%s runs %s" % (host, after.get("commit")))
        ppm = wait_for_screen(host, "workspace", WORKSPACE_WAIT_SECONDS)
        passed.append(SCENARIO_WORKSPACE)
        if dimension_runs(system_state(host)):
            passed.append(SCENARIO_DIMENSION)
        save(rest[0] if rest else SCREENSHOT_FILE, ppm)
    except BaseException:
        evidence.record(test, git, passed, False, built, ROOT)
        raise
    evidence.record(test, git, passed, True, built, ROOT)
    print("The Workspace is up.")


# One command of main() that acts on a Pi. ACCEPTS tells whether it takes the
# arguments after HOST, and RUN carries it out with HOST and those arguments.
# NEEDS_LEASE is True, the default, for a command that writes to or presses
# anything on the Pi, so main() runs it only for the session that holds the
# Pi's lease (require_lease()), and False only for a command that just reads.
Command = collections.namedtuple("Command", "accepts run needs_lease", defaults=(True,))


def any_arguments(rest):
    """True for whatever REST holds: a command that ignores what it is not given."""
    return True


# The commands that act on a Pi, by their name on the command line (see the
# module's docstring). Only status reads without the lease.
COMMANDS = {
    "claim": Command(any_arguments, run_claim),
    "status": Command(any_arguments, lambda host, rest: print(json.dumps(status(host), indent=2)), False),
    "screen": Command(lambda rest: len(rest) == 1, lambda host, rest: save(rest[0], screenshot(host))),
    "key": Command(lambda rest: len(rest) == 1, lambda host, rest: key(host, int(rest[0], 0))),
    "mouse": Command(lambda rest: len(rest) in (2, 3),
                     lambda host, rest: mouse(host, int(rest[0]), int(rest[1]), int(rest[2]) if len(rest) == 3 else 0)),
    "card": Command(lambda rest: rest in (["on"], ["off"]), lambda host, rest: card(host, rest[0] == "on")),
    "log": Command(any_arguments, run_log),
    "firmware-config": Command(lambda rest: len(rest) in (0, 1), run_firmware_config),
    "wait": Command(lambda rest: len(rest) in (1, 2),
                    lambda host, rest: wait_for_screen(host, rest[0],
                                                       int(rest[1]) if len(rest) == 2 else WORKSPACE_WAIT_SECONDS)),
    "shutdown": Command(any_arguments, lambda host, rest: shutdown(host)),
    "put": Command(lambda rest: len(rest) == 1, lambda host, rest: put(host, rest[0])),
    "deploy": Command(lambda rest: len(rest) in (1, 2), run_deploy),
    "run": Command(lambda rest: len(rest) in (0, 1), run_run),
}


def take_who(arguments):
    """ARGUMENTS without WHO_OPTION and the NAME after it, and that NAME, or
    None where ARGUMENTS give none."""
    if WHO_OPTION not in arguments:
        return list(arguments), None
    index = arguments.index(WHO_OPTION)
    return arguments[:index] + arguments[index + 2:], (arguments[index + 1] if index + 1 < len(arguments) else None)


def usage():
    """Prints the module's docstring and returns EXIT_USAGE."""
    print(__doc__.strip())
    return EXIT_USAGE


def main(arguments):
    """Runs one command from ARGUMENTS (see the module's docstring) and
    returns its exit code. A command that needs the lease is checked before
    it starts, and every request it sends is checked again (LEASES)."""
    arguments, who = take_who(arguments)
    if len(arguments) < 2 or WHO_OPTION in arguments:
        return usage()
    name, host, rest = arguments[0], arguments[1], arguments[2:]
    if name == "build" and host in ("pi4", "pi5") and not rest:
        print(build_test_kernel(host[len("pi"):])[0])
        return EXIT_OK
    command = COMMANDS.get(name)
    if command is None:
        return usage()
    try:
        if command.needs_lease:
            require_lease(host, who)
            LEASES[host] = who
        if not command.accepts(rest):
            return usage()
        command.run(host, rest)
    except NoLease as refusal:
        print("testloop: %s" % refusal, file=sys.stderr)
        return refusal.exit_code
    finally:
        LEASES.pop(host, None)
    return EXIT_OK


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except TestLoopError as error:
        print("testloop: %s" % error, file=sys.stderr)
        sys.exit(EXIT_FAILED)

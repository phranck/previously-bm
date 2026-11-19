#!/usr/bin/env python3
"""Drives #157's measurement of a disk image larger than 2 GiB on next4 or next5, under a lease of tests/pi/pilock.py.

    p157_measure.py HOST WHO prepare KERNEL   deploys KERNEL, keeps HOST's previous.cfg, makes the image and attaches it
    p157_measure.py HOST WHO attach           attaches the image as SCSI target 1 in the kept previous.cfg, restarts
                                               the Pi with it and prints READ CAPACITY's lines for target 1
    p157_measure.py HOST WHO type TEXT        types TEXT and Return on the NeXT
    p157_measure.py HOST WHO chord MOD KEY    presses the modifier with USB usage MOD, taps KEY, releases MOD
    p157_measure.py HOST WHO key KEY          taps the key with USB usage KEY
    p157_measure.py HOST WHO point X Y        takes the pointer to the screen's point X, Y left of the dock
    p157_measure.py HOST WHO click X Y        takes the pointer there and clicks
    p157_measure.py HOST WHO double-click X Y takes the pointer there and clicks twice
    p157_measure.py HOST WHO nudge DX DY      moves the pointer by DX, DY in the mouse's units
    p157_measure.py HOST WHO double-click-here  clicks twice where the pointer is
    p157_measure.py HOST WHO screen FILE      keeps the NeXT's screen as FILE, a PNG
    p157_measure.py HOST WHO blocks           prints the image's known blocks as the card holds them
    p157_measure.py HOST WHO cleanup          switches the NeXT off, prints the blocks, puts the kept previous.cfg back
                                               byte for byte, restarts the Pi, removes the image and the kept copy

The measurement routes are boards/raspberry-pi/admin-test/p157_routes.hpp's, on the measurement branch only. A usage is
written in hexadecimal, such as 0xE3 for the left Windows key, which the NeXT takes as Command.
"""

import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time

import checks
import testloop

ROOT = pathlib.Path(__file__).resolve().parents[2]
IMAGE_PATH = "/disks/p157-large.img"
CREATE_ROUTE = "/api/test/p157-image/create"
REMOVE_ROUTE = "/api/test/p157-image/remove"
BLOCKS_ROUTE = "/api/test/p157-image/blocks"
CONFIG_ROUTE = "/api/file/emulator-config"
CAPACITY_MARK = "[P157] READ CAPACITY"
IMAGE_MADE_MARK = "image made, free KB before "
# Making the image builds a chain of clusters over 2 GiB, which takes minutes, and the admin answers once it is done.
IMAGE_SECONDS = 900
DRIVE_KEYS = {
    "szImageName1": IMAGE_PATH,
    "nDeviceType1": "1",
    "bDiskInserted1": "TRUE",
    "bWriteProtected1": "FALSE",
}
USAGE_SPACE = 0x2C
USAGE_LEFT_SHIFT = 0xE1
USAGE_A = 0x04
USAGE_ONE = 0x1E
KEY_UP = 0
KEY_DOWN = 1
DIGITS = "1234567890"
SHIFTED_DIGITS = "!@#$%^&*()"
SYMBOLS = {
    "-": (0x2D, False), "_": (0x2D, True), "=": (0x2E, False), "+": (0x2E, True),
    "[": (0x2F, False), "{": (0x2F, True), "]": (0x30, False), "}": (0x30, True),
    "\\": (0x31, False), "|": (0x31, True), ";": (0x33, False), ":": (0x33, True),
    "'": (0x34, False), '"': (0x34, True), "`": (0x35, False), "~": (0x35, True),
    ",": (0x36, False), "<": (0x36, True), ".": (0x37, False), ">": (0x37, True),
    "/": (0x38, False), "?": (0x38, True),
}
# The time between two typed characters, so the NeXT's keyboard queue keeps their order.
TYPE_PAUSE_SECONDS = 0.05


def kept_config(host):
    """Where HOST's previous.cfg is kept while the image is attached: build/p157/HOST.previous.cfg."""
    return ROOT / "build" / "p157" / (host + ".previous.cfg")


def attached(text):
    """TEXT, a previous.cfg, with the image as SCSI target 1 in its [HardDisk] section."""
    match = re.search(r"(?ms)^\[HardDisk\]\n.*?(?=^\[|\Z)", text)
    if match is None:
        raise testloop.TestLoopError("previous.cfg has no [HardDisk] section")
    section = match.group(0)
    for key, value in DRIVE_KEYS.items():
        line = "%s = %s" % (key, value)
        pattern = r"(?m)^%s = .*$" % re.escape(key)
        if re.search(pattern, section):
            section = re.sub(pattern, line, section, count=1)
        else:
            section = section.rstrip("\n") + "\n" + line + "\n"
    return text[:match.start()] + section + text[match.end():]


def capacity_lines(host):
    """READ CAPACITY's lines in HOST's log."""
    return [line for line in testloop.read_log(host).splitlines() if CAPACITY_MARK in line]


def make_image(host):
    """Makes the image on HOST anew, waiting out an answer that comes too late through the log's line."""
    testloop.request(host, REMOVE_ROUTE, b"", "POST")
    log_before = testloop.read_log(host)
    try:
        testloop.request(host, CREATE_ROUTE, b"", "POST", timeout=IMAGE_SECONDS, answer_seconds=IMAGE_SECONDS)
    except testloop.NoAnswer:
        deadline = time.monotonic() + IMAGE_SECONDS
        while IMAGE_MADE_MARK not in checks.log_since(log_before, testloop.read_log(host)):
            if time.monotonic() > deadline:
                raise
            time.sleep(testloop.POLL_SECONDS)
    lines = [line for line in checks.log_since(log_before, testloop.read_log(host)).splitlines() if IMAGE_MADE_MARK in line]
    print("\n".join(lines))


def restart_with_settings(host, who):
    """Switches HOST's NeXT off from its Workspace where it runs, restarts the Pi, whose Previous reads previous.cfg
    as it starts, and waits for the Workspace. A start of the NeXT alone (checks.start_next()) keeps the drives
    Previous has."""
    if checks.workspace_shown(testloop.system_state(host)):
        checks.power_off(host, who)
    testloop.restart(host)
    checks.wait_for_workspace(host, who)


def prepare(host, who, kernel):
    """Deploys KERNEL on HOST, keeps its previous.cfg, makes and attaches the image, and starts the Pi with it."""
    path = kept_config(host)
    if path.exists():
        raise testloop.TestLoopError("%s exists from an earlier run; cleanup puts it back first" % path)
    status = testloop.deploy(host, kernel)
    print("%s runs %s" % (host, status.get("commit")))
    checks.wait_for_workspace(host, who)
    path.parent.mkdir(parents=True, exist_ok=True)
    original = testloop.request(host, CONFIG_ROUTE)
    path.write_bytes(original)
    make_image(host)
    attach(host, who)


def attach(host, who):
    """Attaches the image as SCSI target 1 in the kept previous.cfg of HOST, restarts the Pi with it, and prints READ
    CAPACITY's lines of the start."""
    original = kept_config(host).read_text(encoding="utf-8")
    testloop.request(host, CONFIG_ROUTE, attached(original).encode("utf-8"), "POST")
    restart_with_settings(host, who)
    print("The Workspace is up with %s as target 1." % IMAGE_PATH)
    print("\n".join(line for line in capacity_lines(host) if "target 1:" in line))


def send_key(host, usage, pressed):
    """Sends one key change of USAGE to HOST: KEY_UP, KEY_DOWN or testloop.KEY_TAPPED."""
    testloop.request(host, "/api/test/key?usage=%d&pressed=%d&id=%d" % (usage, pressed, testloop.next_request_id()),
                     b"", "POST", repeatable=True)


def typed_key(character):
    """The USB usage of CHARACTER on a US keyboard, and whether it needs Shift."""
    if "a" <= character <= "z":
        return USAGE_A + ord(character) - ord("a"), False
    if "A" <= character <= "Z":
        return USAGE_A + ord(character) - ord("A"), True
    if character == " ":
        return USAGE_SPACE, False
    if character == "\n":
        return testloop.USAGE_RETURN, False
    if character in DIGITS:
        return USAGE_ONE + DIGITS.index(character), False
    if character in SHIFTED_DIGITS:
        return USAGE_ONE + SHIFTED_DIGITS.index(character), True
    if character in SYMBOLS:
        return SYMBOLS[character]
    raise testloop.TestLoopError("no US key for %r" % character)


def type_text(host, text):
    """Types TEXT and Return on HOST's NeXT."""
    for character in text + "\n":
        usage, shift = typed_key(character)
        if shift:
            send_key(host, USAGE_LEFT_SHIFT, KEY_DOWN)
        send_key(host, usage, testloop.KEY_TAPPED)
        if shift:
            send_key(host, USAGE_LEFT_SHIFT, KEY_UP)
        time.sleep(TYPE_PAUSE_SECONDS)


def chord(host, modifier, usage):
    """Holds MODIFIER, taps USAGE and lets MODIFIER go, on HOST's NeXT."""
    send_key(host, modifier, KEY_DOWN)
    send_key(host, usage, testloop.KEY_TAPPED)
    send_key(host, modifier, KEY_UP)


def double_click(host):
    """Clicks HOST's left button twice where the pointer is, each request after the answer to the one before, which
    NeXTSTEP takes as a double click."""
    for _ in range(2):
        testloop.mouse(host, 0, 0, checks.LEFT_BUTTON)
        testloop.mouse(host, 0, 0, checks.NO_BUTTON)


def click_at(host, target, clicks=1):
    """Takes HOST's pointer to TARGET, a point (x, y) of the screen left of the dock, as checks.grab_title_bar() takes
    it to a title bar, and clicks there CLICKS times: 0, 1 or 2. Raises checks.CheckFailed where the pointer does not
    get there. A point on the dock is reached with a point beside it and nudge."""
    with tempfile.TemporaryDirectory() as folder:
        checks.move(host, -checks.HOME_DISTANCE, -checks.HOME_DISTANCE, step=checks.HOME_STEP)
        home = testloop.screenshot(host)
        home_tip = tip = (0, 0)
        scale = [checks.FIRST_POINTER_SCALE, checks.FIRST_POINTER_SCALE]
        for _ in range(checks.POINTER_MOVES):
            asked = [round((target[axis] - tip[axis]) / scale[axis]) for axis in (0, 1)]
            checks.move(host, asked[0], asked[1])
            found = checks.pointer_moved(home, testloop.screenshot(host), home_tip, folder)
            if found is None:
                raise checks.CheckFailed("the pointer did not move")
            for axis in (0, 1):
                if asked[axis] and found[axis] != tip[axis]:
                    scale[axis] = (found[axis] - tip[axis]) / asked[axis]
            tip = found
            if checks.near(tip, target):
                if clicks == 2:
                    double_click(host)
                elif clicks == 1:
                    checks.click(host)
                print("pointer at %s, clicked %d times" % (tip, clicks))
                return
    raise checks.CheckFailed("the pointer came to %s, not to %s" % (tip, target))


def screen(host, png):
    """Keeps HOST's screen as PNG, through a PPM beside it."""
    ppm = png + ".ppm"
    testloop.save(ppm, testloop.screenshot(host))
    subprocess.run(["magick", ppm, png], check=True)
    os.remove(ppm)
    print(png)


def blocks(host):
    """Prints the image's known blocks on HOST, one line each."""
    for block in json.loads(testloop.request(host, BLOCKS_ROUTE))["blocks"]:
        print("block %d: %r %s" % (block["block"], chr(block["first"]), "uniform" if block["uniform"] else "mixed"))


def cleanup(host, who):
    """Switches HOST's NeXT off, prints the blocks, puts the kept previous.cfg back, starts the NeXT and removes the
    image and the kept copy."""
    path = kept_config(host)
    if not path.is_file():
        raise testloop.TestLoopError("no kept configuration at %s; the image is left in place" % path)
    state = testloop.system_state(host)
    if checks.workspace_shown(state):
        checks.power_off(host, who)
    elif not checks.next_not_running(state):
        raise testloop.TestLoopError("%s's NeXT runs without its Workspace; bring it to the Workspace or switch it off" % host)
    blocks(host)
    expected = path.read_bytes()
    testloop.request(host, CONFIG_ROUTE, expected, "POST")
    if testloop.request(host, CONFIG_ROUTE) != expected:
        raise testloop.TestLoopError("the configuration put back on %s differs; the image is left in place" % host)
    restart_with_settings(host, who)
    testloop.request(host, REMOVE_ROUTE, b"", "POST")
    path.unlink()
    print("%s has its previous.cfg back byte for byte, its Workspace up, and no %s." % (host, IMAGE_PATH))


def act(host, who, arguments):
    """Runs one command of the module's usage on HOST for WHO's lease."""
    command, rest = arguments[0], arguments[1:]
    if command == "prepare" and len(rest) == 1:
        prepare(host, who, rest[0])
    elif command == "attach" and not rest:
        attach(host, who)
    elif command == "type" and len(rest) == 1:
        type_text(host, rest[0])
    elif command == "chord" and len(rest) == 2:
        chord(host, int(rest[0], 16), int(rest[1], 16))
    elif command == "key" and len(rest) == 1:
        send_key(host, int(rest[0], 16), testloop.KEY_TAPPED)
    elif command in ("point", "click", "double-click") and len(rest) == 2:
        click_at(host, (int(rest[0]), int(rest[1])), ("point", "click", "double-click").index(command))
    elif command == "nudge" and len(rest) == 2:
        checks.move(host, int(rest[0]), int(rest[1]))
    elif command == "double-click-here" and not rest:
        double_click(host)
    elif command == "screen" and len(rest) == 1:
        screen(host, rest[0])
    elif command == "blocks" and not rest:
        blocks(host)
    elif command == "cleanup" and not rest:
        cleanup(host, who)
    else:
        raise testloop.TestLoopError(__doc__.strip().splitlines()[0])


def main(arguments):
    """Runs one command under WHO's lease and returns its exit code."""
    if len(arguments) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    host, who = arguments[0], arguments[1]
    testloop.LEASES[host] = who
    act(host, who, arguments[2:])
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except testloop.TestLoopError as error:
        print("p157_measure: %s" % error, file=sys.stderr)
        sys.exit(1)

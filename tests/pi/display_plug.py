#!/usr/bin/env python3
"""Checks that a display unplugged and plugged in again while a Raspberry Pi
starts stops nothing, with a person at the Pi who only plugs.

    display_plug.py HOST --who NAME

The Pi must show the Workspace with a display plugged in. The check then
waits for the person's first pull of the display's cable, which the admin's
events tell (kernel.hdmi_displays loses a port, tests/pi/events.py). That
pull starts the run: NeXTSTEP is shut down and the Pi restarts
(testloop.shutdown(), testloop.restart()), while the person keeps pulling the
cable and plugging it in again every two seconds or so, untimed, through the
firmware's start, the kernel's start and NeXTSTEP's boot, and leaves it
plugged in at the end. Every state event is printed with the seconds since
the restart was asked for.

It passes once NeXTSTEP shows its Workspace again and the picture
(kernel.picture) has stayed on a port a display is plugged into for
SETTLED_SECONDS. The kernel's lines about the displays since the start
(display_lines()) are printed last, so each edge can be put in its phase.
It fails where the first pull does not come within PULL_WAIT_SECONDS, the
Workspace does not come back, or the picture does not settle on a plugged
port within SETTLE_WAIT_SECONDS.

The check holds the Pi's lease (tests/pi/pilock.py) for all of it, so run it
under pilock.py run with a lease long enough for the wait and the restart.

Only Python's standard library is needed (docs/adr/0008).
"""

import sys
import time

import events
import testloop

# How long the check waits for the first pull, in seconds: `300`, room for the
# person to come to the Pi once told.
PULL_WAIT_SECONDS = 300
# How long the picture has to stay on a plugged port, unchanged, before the
# person counts as done, in seconds: `20`, ten times the two seconds between
# two of their pulls.
SETTLED_SECONDS = 20
# How long the check waits for that after the Workspace came back, in
# seconds: `300`.
SETTLE_WAIT_SECONDS = 300
# The members of the kernel's object the check reads (WriteKernelMembers() in
# interface/admin-utcp/system_state.cpp).
KERNEL_MEMBER = "kernel"
DISPLAYS_MEMBER = "hdmi_displays"
PICTURE_MEMBER = events.PICTURE_MEMBER
PORT_MEMBER = events.PORT_MEMBER
# The words of the kernel's log lines about the displays and the picture that
# display_lines() keeps: a display that came or went (HostAv::WatchDisplays()),
# the picture moving or staying (Pi4Video::TakeDisplays()), the port taken, and
# the mode set.
DISPLAY_WORDS = ("a display came", "a display went", "the picture moves", "the picture stays", "HVS channel",
                 "Video mode", "is not fed by the HVS", "No framebuffer", "runs none of the modes")


def plugged_ports(state):
    """The HDMI ports a display is plugged into, as STATE names them; an
    empty list where it names none."""
    return list((state.get(KERNEL_MEMBER) or {}).get(DISPLAYS_MEMBER) or [])


def picture_port(state):
    """The HDMI port STATE's picture goes to; None where it goes nowhere or
    to the firmware's framebuffer, whose port the firmware chooses."""
    picture = (state.get(KERNEL_MEMBER) or {}).get(PICTURE_MEMBER)
    return picture.get(PORT_MEMBER) if isinstance(picture, dict) else None


def shown_on_plugged_port(state):
    """True where STATE's picture goes to a port a display is plugged into,
    and NeXTSTEP shows its Workspace."""
    port = picture_port(state)
    return (port is not None and port in plugged_ports(state)
            and (state.get(testloop.PREVIOUS_MEMBER) or {}).get(testloop.SCREEN_MEMBER) == testloop.WORKSPACE_SCREEN)


def pulled(before):
    """A condition on a state: true once a port of BEFORE, the plugged ports
    at the start, has lost its display."""
    return lambda state: any(port not in plugged_ports(state) for port in before)


def display_lines(log):
    """The lines of LOG, the kernel's log since the start, that name a display
    or the picture (DISPLAY_WORDS), in their order."""
    return [line for line in log.splitlines() if any(words in line for words in DISPLAY_WORDS)]


def settle(host, started):
    """Prints every state of HOST's stream, with the seconds since STARTED, a
    time.monotonic() time, until the picture has gone to a plugged port with
    the Workspace shown for SETTLED_SECONDS, and returns that state. Raises
    testloop.TestLoopError where that does not happen within
    SETTLE_WAIT_SECONDS of NeXTSTEP's Workspace, or the stream ends first."""
    deadline = time.monotonic() + testloop.WORKSPACE_WAIT_SECONDS + SETTLE_WAIT_SECONDS
    last = None
    since = None
    while True:
        try:
            # A stream is opened anew after each quiet SETTLED_SECONDS, which
            # sends the state as it is, so the time held is measured too while
            # nothing changes.
            for kind, data in events.events(host, min(deadline, time.monotonic() + SETTLED_SECONDS)):
                if kind != events.STATE_EVENT:
                    continue
                if data != last:
                    print("%6.1f s %s" % (time.monotonic() - started, events.describe(kind, data)), flush=True)
                    since = time.monotonic() if shown_on_plugged_port(data) else None
                last = data
                if since is not None and time.monotonic() - since >= SETTLED_SECONDS:
                    return data
        except events.EventsTimedOut:
            pass
        except (testloop.NoAnswer, testloop.Refused):
            # The Pi is still starting, or its admin not yet open for streams.
            time.sleep(testloop.POLL_SECONDS)
        if since is not None and time.monotonic() - since >= SETTLED_SECONDS:
            return last
        if time.monotonic() >= deadline:
            raise testloop.TestLoopError("%s did not show the Workspace on a plugged display for %d s in a row"
                                         % (host, SETTLED_SECONDS))


def run(host):
    """The check, as the module's docstring says; raises
    testloop.TestLoopError where it fails."""
    testloop.require_test_build(host)
    before = events.wait_for_state(host, shown_on_plugged_port, testloop.WORKSPACE_WAIT_SECONDS)
    ports = plugged_ports(before)
    print("%s: Workspace on HDMI%s, displays on %s. Waiting for the first pull." % (host, picture_port(before), ports),
          flush=True)
    events.wait_for_state(host, pulled(ports), PULL_WAIT_SECONDS)
    started = time.monotonic()
    print("%s: first pull seen; shutting NeXTSTEP down and restarting." % host, flush=True)
    testloop.shutdown(host)
    testloop.restart(host)
    settled = settle(host, started)
    print("%s: settled after %.1f s: %s" % (host, time.monotonic() - started, events.describe("state", settled)))
    for line in display_lines(testloop.log_since_start(host)):
        print("  " + line)


def main(arguments):
    """Runs the check on the host ARGUMENTS name with --who NAME, and returns
    testloop.EXIT_OK where it passes, testloop.EXIT_FAILED where it fails, and
    testloop.EXIT_USAGE for any other arguments."""
    arguments, who = testloop.take_who(arguments)
    if len(arguments) != 1:
        print(__doc__.strip())
        return testloop.EXIT_USAGE
    host = arguments[0]
    try:
        testloop.require_lease(host, who)
        testloop.LEASES[host] = who
        run(host)
    except testloop.NoLease as refusal:
        print("display_plug: %s" % refusal, file=sys.stderr)
        return refusal.exit_code
    except testloop.TestLoopError as error:
        print("display_plug: FAILED: %s" % error, file=sys.stderr)
        return testloop.EXIT_FAILED
    finally:
        testloop.LEASES.pop(host, None)
    print("display_plug: PASSED on %s" % host)
    return testloop.EXIT_OK


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

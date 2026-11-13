#!/usr/bin/env python3
"""Records where a test kernel's cores spend their time on a Raspberry Pi,
and turns the recording into a trace that opens in Perfetto.

A test build (make pi4|pi5 PRVSLY_TEST_API=1) samples every core once a
period while a recording runs, and its admin starts, stops and hands over a
recording (docs/BUILDING.md, interface/admin-test/test_routes.hpp).

    profiler.py record HOST TRACE [--seconds SECONDS] [--period-us MICROSECONDS] --who NAME
    profiler.py start HOST [--period-us MICROSECONDS] --who NAME
    profiler.py fetch HOST TRACE --who NAME
    profiler.py convert RECORDING TRACE

record starts a recording, waits SECONDS, DEFAULT_SECONDS where none are
given, stops it and downloads it. start starts one and returns, so the Pi
records while something else happens. fetch stops it and downloads what the
cores' rings hold, the last seconds before something went wrong, or
downloads the last stopped recording where none runs. MICROSECONDS is the
time between two samples of a core; without it the Pi takes its default,
and it refuses a period it does not sample at (docs/BUILDING.md).

record and fetch keep the recording beside TRACE, under its name with the
extension .profile, and convert turns a kept one into TRACE again without a
Pi. Each writes TRACE, which https://ui.perfetto.dev opens, and prints the
most sampled functions of each core and addresses of each emulated CPU
(tests/pi/profiler_summary.py).

The trace names the kernel's functions with the symbols of the test build of
the commit the recording names, which build/pi4 or build/pi5 has to hold;
another build there is refused (tests/pi/profiler_symbols.py).

HOST, the admin's password and the Pi's lease are taken as
tests/pi/testloop.py takes them: record, start and fetch run only for the
session NAME and the lease token in PILOCK_TOKEN that hold HOST's lease, and
exit with testloop.py's EXIT_NO_WHO or EXIT_NO_LEASE before anything reaches
the Pi otherwise.

Only Python's standard library is needed (docs/adr/0008).
"""

import argparse
import json
import os
import sys
import time

import profiler_recording
import profiler_summary
import profiler_symbols
import profiler_trace
import testloop

# The test build's routes of the profiler (kPathProfileStart,
# kPathProfileStop and kPathProfile in interface/admin-test/test_routes.cpp).
START_ROUTE = "/api/test/profile-start"
STOP_ROUTE = "/api/test/profile-stop"
PROFILE_ROUTE = "/api/test/profile"
# The key of the period in a start's query and a stop's answer (kKeyPeriodUs).
PERIOD_KEY = "period_us"
# The members of a stop's answer this tool reads: the seconds the recording
# holds and its size in bytes.
SECONDS_HELD_KEY = "seconds_held"
BYTES_KEY = "bytes"
# The reason the admin gives a stop while no recording runs
# (kReasonProfileNotRecording), after which fetch downloads the last stopped
# recording.
REASON_NOT_RECORDING = "test.profile-not-recording"
# How long record waits between the start and the stop where it is given no
# time: `10` seconds.
DEFAULT_SECONDS = 10.0
# How long the download of a recording may take, in seconds: `900`. The
# largest recording, four rings of 4 MiB, takes about 430 s at the slowest
# rate #205 measured, 2.8 MB in 71.4 s, and this is about twice that.
DOWNLOAD_SECONDS = 900
# The extension of a kept recording, which takes the trace's place in its
# file name.
RECORDING_EXTENSION = ".profile"
# The exit status of a command that did what it should, and of one that did
# not, whose message is on stderr (testloop.EXIT_OK and EXIT_FAILED).
EXIT_OK = testloop.EXIT_OK
EXIT_FAILED = testloop.EXIT_FAILED
# The commands that reach a Pi, which need its lease.
PI_COMMANDS = ("record", "start", "fetch")


class ProfilerError(testloop.TestLoopError):
    """A step of this tool that did not do what it should, with a message
    for people."""


def start(host, period_us=None):
    """Starts a recording on HOST, sampling every PERIOD_US microseconds, or
    at the Pi's default where None."""
    query = "?%s=%d" % (PERIOD_KEY, period_us) if period_us is not None else ""
    testloop.request(host, START_ROUTE + query, b"", "POST")


def stop(host):
    """Stops HOST's recording and returns the stop's answer as a dict: the
    period, the seconds held, the bytes and each core's figures."""
    return json.loads(testloop.request(host, STOP_ROUTE, b"", "POST"))


def download(host, expected_bytes=None):
    """The bytes of HOST's stopped recording, given DOWNLOAD_SECONDS to come
    in. Raises ProfilerError where they are not the EXPECTED_BYTES a stop
    answered."""
    data = testloop.request(host, PROFILE_ROUTE, answer_seconds=DOWNLOAD_SECONDS)
    if expected_bytes is not None and len(data) != expected_bytes:
        raise ProfilerError("the recording came in %d bytes, and the stop said %d" % (len(data), expected_bytes))
    return data


def recording_path(trace_path):
    """The path a recording is kept at beside the trace at TRACE_PATH.
    Raises ProfilerError for a trace named with RECORDING_EXTENSION, which
    the recording would take the place of."""
    base, extension = os.path.splitext(trace_path)
    if extension == RECORDING_EXTENSION:
        raise ProfilerError("%s ends in %s, which the recording kept beside the trace is named with; "
                            "name the trace .pftrace" % (trace_path, RECORDING_EXTENSION))
    return base + RECORDING_EXTENSION


def save(path, data):
    """Writes DATA to PATH, making its folder where it is missing."""
    folder = os.path.dirname(path)
    if folder:
        os.makedirs(folder, exist_ok=True)
    with open(path, "wb") as output:
        output.write(data)


def symbols_for(recording):
    """The symbol table that names RECORDING's addresses: the test build of
    its commit, for its board (profiler_symbols.recording_elf())."""
    return profiler_symbols.SymbolTable.of_elf(profiler_symbols.recording_elf(recording.board, recording.commit))


def convert(data, trace_path):
    """Writes the recording DATA as a trace to TRACE_PATH and prints what it
    wrote and the recording's summary."""
    recording = profiler_recording.read(data)
    symbols = symbols_for(recording)
    began = time.monotonic()
    folder = os.path.dirname(trace_path)
    if folder:
        os.makedirs(folder, exist_ok=True)
    with open(trace_path, "wb") as output:
        packets = profiler_trace.write_trace(recording, symbols, output)
    print("%s holds %d packets of %d cores, written in %.2f s." % (trace_path, packets, len(recording.cores),
                                                                    time.monotonic() - began))
    print(profiler_summary.text(profiler_summary.summarize(recording, symbols)))


def keep_and_convert(data, trace_path):
    """Keeps the recording DATA beside TRACE_PATH and writes its trace."""
    kept = recording_path(trace_path)
    save(kept, data)
    print("%s holds the recording, %d bytes." % (kept, len(data)))
    convert(data, trace_path)


def run_record(arguments):
    """The record command: starts, waits, stops and downloads, then keeps
    and converts the recording."""
    recording_path(arguments.trace)
    start(arguments.host, arguments.period_us)
    print("%s records for %g s." % (arguments.host, arguments.seconds))
    time.sleep(arguments.seconds)
    stopped = stop(arguments.host)
    print("%s stopped: %s s held in %d bytes." % (arguments.host, stopped[SECONDS_HELD_KEY], stopped[BYTES_KEY]))
    keep_and_convert(download(arguments.host, stopped[BYTES_KEY]), arguments.trace)


def run_start(arguments):
    """The start command: starts a recording and returns."""
    start(arguments.host, arguments.period_us)
    print("%s records until profiler.py fetch stops it." % arguments.host)


def run_fetch(arguments):
    """The fetch command: stops the recording where one runs, downloads the
    stopped one, then keeps and converts it."""
    recording_path(arguments.trace)
    expected = None
    try:
        stopped = stop(arguments.host)
        expected = stopped[BYTES_KEY]
        print("%s stopped: %s s held in %d bytes." % (arguments.host, stopped[SECONDS_HELD_KEY], expected))
    except testloop.Refused as refused:
        if refused.reason != REASON_NOT_RECORDING:
            raise
        print("%s records nothing, so its last stopped recording is fetched." % arguments.host)
    keep_and_convert(download(arguments.host, expected), arguments.trace)


def run_convert(arguments):
    """The convert command: a kept recording into a trace again."""
    with open(arguments.recording, "rb") as kept:
        convert(kept.read(), arguments.trace)


def parser():
    """The command line's parser (see the module's docstring)."""
    commands = argparse.ArgumentParser(prog="profiler.py", description=__doc__.strip().splitlines()[0])
    choices = commands.add_subparsers(dest="command", required=True)
    record = choices.add_parser("record")
    record.add_argument("host")
    record.add_argument("trace")
    record.add_argument("--seconds", type=float, default=DEFAULT_SECONDS)
    record.add_argument("--period-us", type=int)
    record.set_defaults(run=run_record)
    begin = choices.add_parser("start")
    begin.add_argument("host")
    begin.add_argument("--period-us", type=int)
    begin.set_defaults(run=run_start)
    fetch = choices.add_parser("fetch")
    fetch.add_argument("host")
    fetch.add_argument("trace")
    fetch.set_defaults(run=run_fetch)
    kept = choices.add_parser("convert")
    kept.add_argument("recording")
    kept.add_argument("trace")
    kept.set_defaults(run=run_convert)
    for command in (record, begin, fetch):
        command.add_argument(testloop.WHO_OPTION)
    return commands


def main(arguments):
    """Runs one command from ARGUMENTS (see the module's docstring) and
    returns its exit status. A command that reaches a Pi is checked for the
    lease before it starts, and every request it sends is checked again
    (testloop.LEASES)."""
    parsed = parser().parse_args(arguments)
    host = getattr(parsed, "host", None)
    try:
        if parsed.command in PI_COMMANDS:
            testloop.require_lease(host, parsed.who)
            testloop.LEASES[host] = parsed.who
        parsed.run(parsed)
    except testloop.NoLease as refusal:
        print("profiler: %s" % refusal, file=sys.stderr)
        return refusal.exit_code
    except (testloop.TestLoopError, profiler_recording.RecordingError, profiler_symbols.SymbolError,
            OSError) as error:
        print("profiler: %s" % error, file=sys.stderr)
        return EXIT_FAILED
    finally:
        testloop.LEASES.pop(host, None)
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

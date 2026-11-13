#!/usr/bin/env python3
"""Turns a profile recording into a Perfetto trace.

    import profiler_trace
    with open(path, "wb") as output:
        written = profiler_trace.write_trace(recording, symbols, output)

Each core has a track, named after the core and the CPU it emulates, with a
child track for its samples and one for each mark and lane it wrote. A
sample is a slice from its time to the core's next sample, at most one
period long, named after the function its program counter lies in and
holding the call stack profiler_stacks.py names, so an area selection shows
the flame graph of the time it covers. A mark's begin and end form a slice
on its lane's track, a single moment is an instant, and an end whose begin
the ring gave up is an instant that says so. A begin whose end the recording
did not reach stays open.

The cores' records are merged by time, and the trace is written packet by
packet as they come (perfetto_trace.py), so no trace is held whole.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import heapq
import itertools

import perfetto_trace
import profiler_recording
import profiler_stacks
from profiler_recording import GuestCpu, Kind, Sample

# The nanoseconds in a second and in a microsecond, which turn the clock's
# counts and the period into the trace's time.
NANOSECONDS_PER_SECOND = 1_000_000_000
NANOSECONDS_PER_MICROSECOND = 1_000
# A core's track has the uuid of its number plus one, shifted up by
# CORE_UUID_SHIFT bits, so the tracks below it fit under it: `16`.
CORE_UUID_SHIFT = 16
# The uuid of a core's samples track, past the core's: `1` further.
SAMPLES_TRACK_OFFSET = 1
# The uuid of a mark's track in lane 0, past the core's: `2` further. Each
# lane of a mark is one further, and each mark LANES_PER_MARK further.
MARK_TRACK_OFFSET = 2
# The lanes a mark has: `256`, as a head holds a lane in eight bits
# (core/profiler/records.hpp).
LANES_PER_MARK = 256
# Where the samples track lies among a core's tracks: first, at rank `0`. A
# mark's track lies at its uuid's offset from the core's.
SAMPLES_RANK = 0
# The names of the tracks: a core's, a core's that emulates a CPU, the
# samples', a mark's in a lane other than 0, and a mark the header names
# none for.
CORE_NAME = "Core %d"
GUEST_CORE_NAME = "Core %d, %s"
SAMPLES_NAME = "Samples"
LANE_NAME = "%s, lane %d"
UNNAMED_MARK = "Mark %d"
# The name of an instant for an end whose begin the ring gave up.
UNBEGUN_END_NAME = "%s ends, begun before the recording"
# The names of the emulated CPUs in a core's track's name.
GUEST_NAMES = {GuestCpu.M68K: "m68k", GuestCpu.I860: "i860"}
# The order of a trace's events at one time: an end first, so a slice that
# ends where the next begins is closed before it, then begins and instants.
ENDS_FIRST = 0
OTHERS_AFTER = 1
# What an event does on its track.
BEGIN = "begin"
END = "end"
INSTANT = "instant"
# The mark and lane of a sample's event, which lies on the samples track.
NO_MARK = None


def nanoseconds(ticks, clock_hz):
    """TICKS, counts of a clock of CLOCK_HZ, in whole nanoseconds."""
    return ticks * NANOSECONDS_PER_SECOND // clock_hz


def core_uuid(core):
    """The uuid of the track of core number CORE."""
    return (core + 1) << CORE_UUID_SHIFT


def mark_track_offset(mark, lane):
    """The offset of the track of MARK in LANE from its core's uuid, which is
    also its rank among the core's tracks."""
    return MARK_TRACK_OFFSET + mark * LANES_PER_MARK + lane


def mark_name(recording, mark):
    """The name RECORDING's header gives MARK, or UNNAMED_MARK."""
    return recording.marks[mark] if mark < len(recording.marks) else UNNAMED_MARK % mark


def core_name(core, guest):
    """The name of the track of core number CORE, which emulates GUEST."""
    return GUEST_CORE_NAME % (core, GUEST_NAMES[guest]) if guest in GUEST_NAMES else CORE_NAME % core


def core_events(number, core, recording, symbols):
    """Yields the events of core number NUMBER, CORE, in the order of their
    times, each (time, order, number, serial, action, mark, lane, name,
    stack). TIME is in nanoseconds, ORDER is ENDS_FIRST or OTHERS_AFTER and
    SERIAL counts the core's events, so two events never compare beyond it.
    ACTION is BEGIN, END or INSTANT, MARK and LANE are NO_MARK for a sample
    and its mark and lane for a mark, NAME the event's name and STACK a
    sample's call stack, outermost first. SYMBOLS names the stacks."""
    serial = itertools.count()
    period = recording.period_us * NANOSECONDS_PER_MICROSECOND
    sample_ends = None
    open_steps = collections.Counter()
    for record in profiler_recording.records(core):
        time = nanoseconds(record.ticks, recording.clock_hz)
        if sample_ends is not None and (sample_ends <= time or isinstance(record, Sample)):
            yield (min(sample_ends, time), ENDS_FIRST, number, next(serial), END, NO_MARK, NO_MARK, None, None)
            sample_ends = None
        if isinstance(record, Sample):
            stack = profiler_stacks.call_stack(record, symbols)
            yield (time, OTHERS_AFTER, number, next(serial), BEGIN, NO_MARK, NO_MARK, stack[-1], stack)
            sample_ends = time + period
            continue
        step = (record.mark, record.lane)
        name = mark_name(recording, record.mark)
        if record.kind == Kind.MARK_BEGIN:
            open_steps[step] += 1
            yield (time, OTHERS_AFTER, number, next(serial), BEGIN, record.mark, record.lane, name, None)
        elif record.kind == Kind.MARK_END and open_steps[step]:
            open_steps[step] -= 1
            yield (time, ENDS_FIRST, number, next(serial), END, record.mark, record.lane, None, None)
        elif record.kind == Kind.MARK_END:
            yield (time, OTHERS_AFTER, number, next(serial), INSTANT, record.mark, record.lane,
                   UNBEGUN_END_NAME % name, None)
        else:
            yield (time, OTHERS_AFTER, number, next(serial), INSTANT, record.mark, record.lane, name, None)
    if sample_ends is not None:
        yield (sample_ends, ENDS_FIRST, number, next(serial), END, NO_MARK, NO_MARK, None, None)


def write_trace(recording, symbols, output):
    """Writes RECORDING, a profiler_recording.Recording, to OUTPUT, a file
    open for writing bytes, as a Perfetto trace, its stacks named with
    SYMBOLS, a profiler_symbols.SymbolTable. Returns the packets written."""
    writer = perfetto_trace.TraceWriter(output)
    for number, core in enumerate(recording.cores):
        writer.track(core_uuid(number), core_name(number, core.guest), ordered_children=True)
        writer.track(core_uuid(number) + SAMPLES_TRACK_OFFSET, SAMPLES_NAME, parent=core_uuid(number),
                     rank=SAMPLES_RANK)
    lanes = set()
    streams = [core_events(number, core, recording, symbols) for number, core in enumerate(recording.cores)]
    for time, _, number, _, action, mark, lane, name, stack in heapq.merge(*streams):
        if mark is NO_MARK:
            track = core_uuid(number) + SAMPLES_TRACK_OFFSET
        else:
            offset = mark_track_offset(mark, lane)
            track = core_uuid(number) + offset
            if (number, mark, lane) not in lanes:
                lanes.add((number, mark, lane))
                named = mark_name(recording, mark)
                writer.track(track, LANE_NAME % (named, lane) if lane else named, parent=core_uuid(number),
                             rank=offset)
        if action == BEGIN:
            writer.slice_begin(time, track, name, stack)
        elif action == END:
            writer.slice_end(time, track)
        else:
            writer.instant(time, track, name)
    return writer.packets

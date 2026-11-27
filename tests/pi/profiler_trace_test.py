#!/usr/bin/env python3
"""Tests of profiler_trace.py: the recording core/profiler/recording_fixture_test
writes with the kernel's writers becomes a trace with a track for each core,
its samples as slices that end at the next sample or after a period, with
their call stacks, and its marks as slices and instants on their lanes'
tracks, all in the order of their times.

    python3 tests/pi/profiler_trace_test.py

The trace is decoded with the wire reader of perfetto_trace_test.py.

Only Python's standard library is needed (docs/adr/0008).
"""

import dataclasses
import io
import unittest

import perfetto_trace as trace
import profiler_recording
import profiler_stacks
import profiler_trace
from perfetto_trace_test import field, fields, one
from profiler_recording import Kind, Mark, Sample
from profiler_recording_test import RecordingFixture
from profiler_symbols import Function, SymbolTable

# The fixture's kernel code lies from FIRST_CODE on in steps of CODE_STEP
# (kCodeBase and kCodeStep in core/profiler/recording_fixture_test.cpp). The
# test's symbol table has a function of that size at each step, CODE_FUNCTIONS
# of them, which covers every address the fixture writes.
FIRST_CODE = 0x0008_0000
CODE_STEP = 0x100
CODE_FUNCTIONS = 4096
SYMBOLS = SymbolTable([Function(FIRST_CODE + index * CODE_STEP, FIRST_CODE + (index + 1) * CODE_STEP, "f%d" % index)
                       for index in range(CODE_FUNCTIONS)])
# Periods that are longer and shorter than the fixture's records lie apart
# (kTicksApart, a millisecond), in microseconds.
LONG_PERIOD_US = 5000
SHORT_PERIOD_US = 100
# The nanoseconds in a second and in a microsecond, by which the test computes
# the trace's times itself.
NANOSECONDS_PER_SECOND = 10 ** 9
NANOSECONDS_PER_MICROSECOND = 1000
# The fixture's mark whose steps run in a lane, and that lane (kRequestMark
# and kRequestLane).
REQUEST_MARK = 1
REQUEST_LANE = 3
# The tracks of the fixture's trace: each of its two cores' track and samples'
# track, core 0's two marks' tracks and core 1's one.
FIXTURE_TRACKS = 7


def decode(data):
    """The tracks and events of the trace DATA: the tracks as {uuid: (name,
    parent, rank)}, the events as (timestamp, type, track, name, stack) in
    the trace's order, with names and stacks looked up in what the packets
    before and with them interned."""
    tracks = {}
    events = []
    names, functions, frames, stacks = {}, {}, {}, {}
    for number, packet in fields(data):
        assert number == trace.TRACE_PACKET
        for descriptor in field(packet, trace.PACKET_TRACK_DESCRIPTOR):
            parent = field(descriptor, trace.TRACK_PARENT_UUID)
            rank = field(descriptor, trace.TRACK_SIBLING_ORDER_RANK)
            tracks[one(descriptor, trace.TRACK_UUID)] = (one(descriptor, trace.TRACK_NAME).decode(),
                                                         parent[0] if parent else None, rank[0] if rank else None)
        for interned in field(packet, trace.PACKET_INTERNED_DATA):
            for entry in field(interned, trace.INTERNED_EVENT_NAMES):
                names[one(entry, trace.INTERNED_IID)] = one(entry, trace.EVENT_NAME_NAME).decode()
            for entry in field(interned, trace.INTERNED_FUNCTION_NAMES):
                functions[one(entry, trace.INTERNED_IID)] = one(entry, trace.INTERNED_STRING_STR).decode()
            for entry in field(interned, trace.INTERNED_FRAMES):
                frames[one(entry, trace.INTERNED_IID)] = functions[one(entry, trace.FRAME_FUNCTION_NAME_ID)]
            for entry in field(interned, trace.INTERNED_CALLSTACKS):
                stacks[one(entry, trace.INTERNED_IID)] = tuple(frames[frame]
                                                               for frame in field(entry, trace.CALLSTACK_FRAME_IDS))
        for event in field(packet, trace.PACKET_TRACK_EVENT):
            name = field(event, trace.EVENT_NAME_IID)
            stack = field(event, trace.EVENT_CALLSTACK_IID)
            events.append((one(packet, trace.PACKET_TIMESTAMP), one(event, trace.EVENT_TYPE),
                           one(event, trace.EVENT_TRACK_UUID), names[name[0]] if name else None,
                           stacks[stack[0]] if stack else None))
    return tracks, events


def written(recording):
    """RECORDING written as a trace, decoded."""
    output = io.BytesIO()
    profiler_trace.write_trace(recording, SYMBOLS, output)
    return decode(output.getvalue())


def nanoseconds(recording, ticks):
    """TICKS of RECORDING's clock in nanoseconds, computed here from the clock's frequency."""
    return ticks * NANOSECONDS_PER_SECOND // recording.clock_hz


class TraceTest(unittest.TestCase):
    """The fixture's recording becomes the trace the module describes."""

    @classmethod
    def setUpClass(cls):
        RecordingFixture.load()
        cls.recording = profiler_recording.read(RecordingFixture.data)

    def records(self, core):
        """The records of core number CORE."""
        return list(profiler_recording.records(self.recording.cores[core]))

    def test_tracks(self):
        """Each core has its track, named after it and its CPU, with its
        samples' track first and a track for each mark and lane it wrote."""
        tracks, _ = written(self.recording)
        core0, core1 = profiler_trace.core_uuid(0), profiler_trace.core_uuid(1)
        samples = profiler_trace.SAMPLES_TRACK_OFFSET
        self.assertEqual(tracks[core0], ("Core 0", None, None))
        self.assertEqual(tracks[core1], ("Core 1, m68k", None, None))
        self.assertEqual(tracks[core0 + samples], ("Samples", core0, profiler_trace.SAMPLES_RANK))
        frame = profiler_trace.mark_track_offset(0, 0)
        request = profiler_trace.mark_track_offset(REQUEST_MARK, REQUEST_LANE)
        self.assertEqual(tracks[core0 + frame], ("NeXT frame", core0, frame))
        self.assertEqual(tracks[core0 + request], ("Admin request, lane 3", core0, request))
        self.assertEqual(tracks[core1 + frame], ("NeXT frame", core1, frame))
        self.assertEqual(len(tracks), FIXTURE_TRACKS)

    def test_in_order_of_time(self):
        """The events come in the order of their times, across the cores."""
        _, events = written(self.recording)
        times = [event[0] for event in events]
        self.assertEqual(times, sorted(times))

    def sample_slices(self, recording, core):
        """The samples track's events of core number CORE in RECORDING's
        trace: (begin, end, name, stack) for each slice."""
        _, events = written(recording)
        track = profiler_trace.core_uuid(core) + profiler_trace.SAMPLES_TRACK_OFFSET
        mine = [event for event in events if event[2] == track]
        begins = [event for event in mine if event[1] == trace.TYPE_SLICE_BEGIN]
        ends = [event for event in mine if event[1] == trace.TYPE_SLICE_END]
        self.assertEqual(len(begins), len(ends))
        self.assertEqual([event[1] for event in mine], [trace.TYPE_SLICE_BEGIN, trace.TYPE_SLICE_END] * len(begins))
        return [(begin[0], end[0], begin[3], begin[4]) for begin, end in zip(begins, ends)]

    def test_samples_end_at_the_next_sample(self):
        """With a period longer than the time between two samples, a sample's
        slice ends where the next one begins, and the last one after a
        period."""
        recording = dataclasses.replace(self.recording, period_us=LONG_PERIOD_US)
        for core in range(len(recording.cores)):
            samples = [record for record in self.records(core) if isinstance(record, Sample)]
            begins = [nanoseconds(recording, sample.ticks) for sample in samples]
            ends = begins[1:] + [begins[-1] + LONG_PERIOD_US * NANOSECONDS_PER_MICROSECOND]
            expected = [(begin, end, profiler_stacks.call_stack(sample, SYMBOLS)[-1],
                         profiler_stacks.call_stack(sample, SYMBOLS))
                        for begin, end, sample in zip(begins, ends, samples)]
            self.assertEqual(self.sample_slices(recording, core), expected)

    def test_samples_end_after_a_period(self):
        """With a period shorter than the time between two samples, each
        sample's slice ends one period after it begins."""
        recording = dataclasses.replace(self.recording, period_us=SHORT_PERIOD_US)
        for core in range(len(recording.cores)):
            slices = self.sample_slices(recording, core)
            self.assertTrue(slices)
            period = SHORT_PERIOD_US * NANOSECONDS_PER_MICROSECOND
            self.assertTrue(all(end - begin == period for begin, end, _, _ in slices))

    def test_marks(self):
        """A mark's begin and end form a slice on its lane's track, an end
        whose begin the ring gave up is an instant that says so, and a
        single moment is an instant."""
        _, events = written(self.recording)
        for core in range(len(self.recording.cores)):
            expected = []
            open_steps = set()
            for mark in (record for record in self.records(core) if isinstance(record, Mark)):
                track = profiler_trace.core_uuid(core) + profiler_trace.mark_track_offset(mark.mark, mark.lane)
                time = nanoseconds(self.recording, mark.ticks)
                name = self.recording.marks[mark.mark]
                if mark.kind == Kind.MARK_BEGIN:
                    open_steps.add((mark.mark, mark.lane))
                    expected.append((time, trace.TYPE_SLICE_BEGIN, track, name, None))
                elif mark.kind == Kind.MARK_END and (mark.mark, mark.lane) in open_steps:
                    open_steps.discard((mark.mark, mark.lane))
                    expected.append((time, trace.TYPE_SLICE_END, track, None, None))
                elif mark.kind == Kind.MARK_END:
                    unbegun = profiler_trace.UNBEGUN_END_NAME % name
                    expected.append((time, trace.TYPE_INSTANT, track, unbegun, None))
                else:
                    expected.append((time, trace.TYPE_INSTANT, track, name, None))
            samples = profiler_trace.core_uuid(core) + profiler_trace.SAMPLES_TRACK_OFFSET
            mine = [event for event in events
                    if profiler_trace.core_uuid(core) < event[2] < profiler_trace.core_uuid(core + 1)
                    and event[2] != samples]
            self.assertEqual(mine, expected)
        kinds = {(event[1], event[3]) for event in events}
        self.assertIn((trace.TYPE_INSTANT, profiler_trace.UNBEGUN_END_NAME % "NeXT frame"), kinds)
        self.assertIn((trace.TYPE_INSTANT, "NeXT frame"), kinds)


if __name__ == "__main__":
    unittest.main()

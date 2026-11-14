#!/usr/bin/env python3
"""Tests of profiler_steps.py: begin and end records pair by mark and lane,
and their durations become a summary without counting steps the ring did not
keep whole.

    python3 tests/pi/profiler_steps_test.py

Only Python's standard library is needed (docs/adr/0008).
"""

import unittest

import profiler_steps
from profiler_recording import Kind, Mark, Sample

# A clock whose counts are milliseconds, which keeps the fixtures' durations
# easy to read.
CLOCK_HZ = 1000
# The mark used where the fixture does not need a particular identifier.
MARK = 2
# The first and second lanes of steps that overlap.
FIRST_LANE = 1
SECOND_LANE = 2


def mark(kind, ticks, lane=0):
    """A mark of MARK and LANE at TICKS."""
    return Mark(kind, ticks, MARK, lane)


def paired_ticks(records):
    """(end, begin) for each matched end in RECORDS."""
    return [(end.ticks, begin.ticks) for end, begin in profiler_steps.pair_marks(records)
            if end.kind == Kind.MARK_END and begin is not None]


class PairingTest(unittest.TestCase):
    """Only an end with a begin on the same mark and lane forms a step."""

    def test_nested_and_overlapping_steps(self):
        """An end pairs with the latest begin still open on its lane."""
        records = [
            mark(Kind.MARK_BEGIN, 100, FIRST_LANE),
            mark(Kind.MARK_BEGIN, 200, FIRST_LANE),
            mark(Kind.MARK_END, 250, FIRST_LANE),
            mark(Kind.MARK_END, 400, FIRST_LANE),
            mark(Kind.MARK_BEGIN, 500, SECOND_LANE),
            mark(Kind.MARK_END, 550, SECOND_LANE),
        ]
        self.assertEqual(paired_ticks(records), [(250, 200), (400, 100), (550, 500)])

    def test_samples_pass_through_for_the_trace(self):
        """A sample does not disturb pairing and reaches the trace in record order."""
        begin = mark(Kind.MARK_BEGIN, 100)
        sample = Sample(150, 0, 0, 0, ())
        end = mark(Kind.MARK_END, 200)
        self.assertEqual(list(profiler_steps.pair_marks([begin, sample, end])), [(begin, None), (sample, None), (end, begin)])

    def test_an_end_without_its_begin_stays_unpaired(self):
        """A ring that gave up the begin produces no negative or invented duration."""
        unmatched = mark(Kind.MARK_END, 100)
        instant = mark(Kind.MARK_INSTANT, 200)
        self.assertEqual(list(profiler_steps.pair_marks([unmatched, instant])), [(unmatched, None), (instant, None)])


class StepSummaryTest(unittest.TestCase):
    """The summary holds the completed steps and counts what is incomplete."""

    def test_durations_and_incomplete_steps(self):
        """Durations use the recording's clock, and open or unmatched marks stay visible."""
        records = [
            mark(Kind.MARK_BEGIN, 0),
            mark(Kind.MARK_END, 1),
            mark(Kind.MARK_BEGIN, 10),
            mark(Kind.MARK_END, 13),
            mark(Kind.MARK_BEGIN, 20),
            mark(Kind.MARK_END, 22),
            mark(Kind.MARK_BEGIN, 30),
            mark(Kind.MARK_END, 40, FIRST_LANE),
        ]
        summary, lane_summary = profiler_steps.summarize(records, CLOCK_HZ, ("NeXT frame", "Admin request", "File write"))
        self.assertEqual((summary.mark, summary.lane, summary.name), (MARK, 0, "File write"))
        self.assertEqual(summary.durations_ns, (1_000_000, 3_000_000, 2_000_000))
        self.assertEqual((summary.unfinished, summary.unmatched), (1, 0))
        self.assertEqual((lane_summary.lane, lane_summary.durations_ns, lane_summary.unmatched),
                         (FIRST_LANE, (), 1))

    def test_instants_do_not_make_a_step_summary(self):
        """A single moment has no duration and needs no duration line."""
        self.assertEqual(profiler_steps.summarize([mark(Kind.MARK_INSTANT, 1)], CLOCK_HZ, ("One", "Two", "Three")), [])


if __name__ == "__main__":
    unittest.main()

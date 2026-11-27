#!/usr/bin/env python3
"""Tests of profiler_summary.py: for the recording
core/profiler/recording_fixture_test writes, each core's samples, overwritten
records, short chains and most sampled functions are counted, the emulated
CPU's addresses are counted for the core that runs it, and the text names
them with their shares. Completed steps have their durations summarized.

    python3 tests/pi/profiler_summary_test.py

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import unittest

import profiler_recording
import profiler_steps
import profiler_summary
from profiler_recording import GuestCpu, Sample
from profiler_recording_test import RecordingFixture
from profiler_trace_test import SYMBOLS

# The fixture's core that emulates the m68k (kGuestCore).
GUEST_CORE = 1


class SummaryTest(unittest.TestCase):
    """The summary counts what the recording holds."""

    @classmethod
    def setUpClass(cls):
        RecordingFixture.load()
        cls.recording = profiler_recording.read(RecordingFixture.data)
        cls.summaries = profiler_summary.summarize(cls.recording, SYMBOLS)

    def samples(self, core):
        """The samples of core number CORE."""
        return [record for record in profiler_recording.records(self.recording.cores[core])
                if isinstance(record, Sample)]

    def test_counts(self):
        """Each core's samples, overwritten records and chains of at most one
        return address are counted."""
        for core, summary in enumerate(self.summaries):
            samples = self.samples(core)
            self.assertEqual((summary.number, summary.samples, summary.overwrote, summary.short_chains),
                             (core, len(samples), self.recording.cores[core].records_overwritten,
                              sum(len(sample.frames) <= 1 for sample in samples)))
        self.assertTrue(any(summary.overwrote for summary in self.summaries))
        self.assertTrue(any(summary.short_chains for summary in self.summaries))

    def test_functions(self):
        """The most sampled functions are those the program counters lie in,
        the most first, at most TOP of them."""
        for core, summary in enumerate(self.summaries):
            counts = collections.Counter(SYMBOLS.name_at(sample.pc) for sample in self.samples(core))
            self.assertEqual(sorted(summary.functions), sorted(counts.most_common(profiler_summary.TOP)))
            self.assertLessEqual(len(summary.functions), profiler_summary.TOP)

    def test_guest_addresses(self):
        """The core that emulates the m68k counts its addresses; the other
        core counts none."""
        guest = self.summaries[GUEST_CORE]
        self.assertEqual(guest.guest, GuestCpu.M68K)
        addresses = collections.Counter(sample.guest_pc for sample in self.samples(GUEST_CORE))
        self.assertEqual(sorted(guest.guest_addresses), sorted(addresses.most_common(profiler_summary.TOP)))
        self.assertEqual(guest.guest_samples, len(self.samples(GUEST_CORE)))
        self.assertEqual(self.summaries[0].guest_addresses, [])

    def test_step_summaries(self):
        """Each core carries the durations of its own marks and lanes."""
        for number, summary in enumerate(self.summaries):
            records = profiler_recording.records(self.recording.cores[number])
            self.assertEqual(summary.steps, profiler_steps.summarize(records, self.recording.clock_hz,
                                                                    self.recording.marks))

    def test_text(self):
        """The text has a head line for each core, naming the m68k for its
        core, and a line for each function and address with its share."""
        lines = profiler_summary.text(self.summaries).splitlines()
        heads = [line for line in lines if line.startswith("Core ")]
        self.assertEqual(len(heads), len(self.summaries))
        self.assertTrue(heads[GUEST_CORE].startswith("Core 1, m68k: %d samples" % self.summaries[GUEST_CORE].samples))
        name, count = self.summaries[0].functions[0]
        share = 100.0 * count / self.summaries[0].samples
        self.assertIn("  %5.1f%%  %7d  %s" % (share, count, name), lines)
        self.assertIn("  m68k addresses, in %d samples taken while it ran:" % self.summaries[GUEST_CORE].guest_samples,
                      lines)

    def test_step_duration_text(self):
        """A step line gives its count and duration statistics in milliseconds."""
        step = profiler_steps.StepSummary(2, 3, "File write", (1_000_000, 3_000_000, 2_000_000), 1, 1)
        text = profiler_summary.text([profiler_summary.CoreSummary(0, GuestCpu.NONE, steps=[step])])
        self.assertIn("  File write, lane 3: 3 completed, total 6.000 ms, mean 2.000 ms, median 2.000 ms, "
                      "min 1.000 ms, max 3.000 ms; open 1, unmatched ends 1", text.splitlines())

    def test_step_without_a_completed_duration(self):
        """A mark with no whole step still reports its incomplete records."""
        step = profiler_steps.StepSummary(2, 0, "File write", (), 1, 1)
        text = profiler_summary.text([profiler_summary.CoreSummary(0, GuestCpu.NONE, steps=[step])])
        self.assertIn("  File write: 0 completed; open 1, unmatched ends 1", text.splitlines())

    def test_no_samples(self):
        """A core without samples has a share of 0, not a division by 0."""
        self.assertEqual(profiler_summary.share(0, 0), 0.0)


if __name__ == "__main__":
    unittest.main()

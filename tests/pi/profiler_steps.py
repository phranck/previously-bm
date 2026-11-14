#!/usr/bin/env python3
"""Pairs a recording's step marks and summarizes how long the steps took.

    for end, begin in profiler_steps.pair_marks(profiler_recording.records(core)):
        ...

pair_marks yields every Sample and Mark as (record, begin), so a trace keeps
its record order. For a matched MARK_END, begin is its MARK_BEGIN; otherwise
begin is None. Ends and begins pair on the same mark and lane, with nested
steps on one lane matched latest first.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import dataclasses

from profiler_recording import Kind, Mark

# The nanoseconds in a second, which turn a duration of the recording's clock
# into the unit the trace and the summary use.
NANOSECONDS_PER_SECOND = 1_000_000_000


@dataclasses.dataclass(frozen=True)
class StepSummary:
    """The completed and incomplete steps of one mark and lane on one core.

    MARK and LANE identify the step, NAME comes from the recording's header,
    DURATIONS_NS holds each completed step's duration in nanoseconds in record
    order, UNFINISHED counts begins whose ends are absent, and UNMATCHED counts
    ends whose begins are absent.
    """

    mark: int
    lane: int
    name: str
    durations_ns: tuple
    unfinished: int = 0
    unmatched: int = 0


def mark_name(marks, mark):
    """The name MARKS gives MARK, or its number where the header names none."""
    return marks[mark] if mark < len(marks) else "Mark %d" % mark


def pair_marks(records):
    """Yields each record as (record, matching begin), passing Samples through."""
    open_steps = {}
    for record in records:
        if not isinstance(record, Mark):
            yield record, None
            continue
        step = (record.mark, record.lane)
        if record.kind == Kind.MARK_BEGIN:
            open_steps.setdefault(step, []).append(record)
        elif record.kind == Kind.MARK_END and open_steps.get(step):
            begins = open_steps.pop(step)
            yield record, begins.pop()
            if begins:
                open_steps[step] = begins
            continue
        yield record, None


def summarize(records, clock_hz, marks):
    """The StepSummary of each mark and lane that has a begin or an end.

    RECORDS are one core's records, CLOCK_HZ is the recording's clock and MARKS
    are its mark names. Instants do not appear. A begin or end the ring gave up
    makes no duration; its count remains in unfinished or unmatched.
    """
    durations = collections.defaultdict(list)
    unfinished = collections.Counter()
    unmatched = collections.Counter()
    seen = set()
    for record, begin in pair_marks(records):
        if not isinstance(record, Mark):
            continue
        step = (record.mark, record.lane)
        if record.kind == Kind.MARK_BEGIN:
            unfinished[step] += 1
        elif record.kind == Kind.MARK_END and begin is not None:
            unfinished[step] -= 1
            durations[step].append((record.ticks - begin.ticks) * NANOSECONDS_PER_SECOND // clock_hz)
        elif record.kind == Kind.MARK_END:
            unmatched[step] += 1
        else:
            continue
        seen.add(step)
    return [StepSummary(mark, lane, mark_name(marks, mark), tuple(durations[(mark, lane)]),
                        unfinished[(mark, lane)], unmatched[(mark, lane)])
            for mark, lane in sorted(seen)]

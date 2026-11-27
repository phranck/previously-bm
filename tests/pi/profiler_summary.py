#!/usr/bin/env python3
"""Summarizes a profile recording for the terminal.

    import profiler_summary
    print(profiler_summary.text(profiler_summary.summarize(recording, symbols)))

For each core it counts the samples, the records the core's ring gave up and
the samples whose chain of frame records holds at most one return address,
which tells how far the stacks in the trace reach. It names the TOP functions
the program counter was found in most, with their share of the core's
samples. For a core that emulates a CPU, it names the TOP addresses of that
CPU the samples found most, because the trace names kernel functions only
and the NeXT's own code shows only here. Each mark and lane also gets the
count and duration statistics of its completed steps.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import dataclasses
import statistics

import profiler_recording
import profiler_steps
from profiler_recording import GuestCpu, Sample

# How many functions and addresses the summary names for a core: `10`.
TOP = 10
# A chain that holds at most this many return addresses counts as short: `1`,
# a walk that ended at the first frame record or found none.
SHORT_CHAIN_FRAMES = 1
# The emulated CPU's program counter of a sample taken while that CPU did not
# run: `0`.
NO_GUEST_PC = 0
# The share a count is printed as: a percentage.
PERCENT = 100
# The nanoseconds in the milliseconds a step's duration is printed in.
NANOSECONDS_PER_MILLISECOND = 1_000_000
# How the summary names the emulated CPUs.
GUEST_NAMES = {GuestCpu.M68K: "m68k", GuestCpu.I860: "i860"}
# The format of an emulated CPU's address: eight hexadecimal digits.
GUEST_ADDRESS_FORMAT = "0x%08x"
# The lines of the summary: a core's head line, a core's head line for one
# that emulates a CPU, a function's or an address's line, and the line before
# a CPU's addresses.
CORE_LINE = "Core %d: %d samples, %d records overwritten, %d with at most one return address"
GUEST_CORE_LINE = "Core %d, %s: %d samples, %d records overwritten, %d with at most one return address"
ENTRY_LINE = "  %5.1f%%  %7d  %s"
GUEST_LINE = "  %s addresses, in %d samples taken while it ran:"
# A step's lane, present only where it is not 0.
STEP_LANE = ", lane %d"
# The duration statistics of a mark with at least one whole step.
STEP_LINE = ("  %s: %d completed, total %.3f ms, mean %.3f ms, median %.3f ms, min %.3f ms, max %.3f ms")
# A mark with no whole step has no duration statistics.
STEP_WITHOUT_DURATIONS = "  %s: 0 completed"
# The incomplete records of a step, appended only where some are present.
STEP_INCOMPLETE = "; open %d, unmatched ends %d"


@dataclasses.dataclass
class CoreSummary:
    """What the summary says of core number NUMBER, which emulates GUEST:
    its SAMPLES, the records its ring OVERWROTE, its samples with
    SHORT_CHAINS, its FUNCTIONS and, for an emulated CPU, its GUEST_ADDRESSES,
    each a list of (name or address, samples) of the TOP most sampled, and
    GUEST_SAMPLES, the samples taken while that CPU ran. STEPS holds the
    StepSummary of each mark and lane that has a begin or an end.
    """

    number: int
    guest: GuestCpu
    samples: int = 0
    overwrote: int = 0
    short_chains: int = 0
    functions: list = dataclasses.field(default_factory=list)
    guest_samples: int = 0
    guest_addresses: list = dataclasses.field(default_factory=list)
    steps: list = dataclasses.field(default_factory=list)


def summarize_core(number, core, symbols):
    """The CoreSummary of CORE, core number NUMBER of a recording, its
    functions named with SYMBOLS, a profiler_symbols.SymbolTable."""
    functions = collections.Counter()
    guest_addresses = collections.Counter()
    summary = CoreSummary(number, core.guest, overwrote=core.records_overwritten)
    for record in profiler_recording.records(core):
        if not isinstance(record, Sample):
            continue
        summary.samples += 1
        summary.short_chains += len(record.frames) <= SHORT_CHAIN_FRAMES
        functions[symbols.name_at(record.pc)] += 1
        if record.guest_pc != NO_GUEST_PC:
            guest_addresses[record.guest_pc] += 1
    summary.functions = functions.most_common(TOP)
    summary.guest_samples = sum(guest_addresses.values())
    summary.guest_addresses = guest_addresses.most_common(TOP)
    return summary


def summarize(recording, symbols):
    """The CoreSummary of each core of RECORDING, core 0's first."""
    summaries = [summarize_core(number, core, symbols) for number, core in enumerate(recording.cores)]
    for number, summary in enumerate(summaries):
        records = profiler_recording.records(recording.cores[number])
        summary.steps = profiler_steps.summarize(records, recording.clock_hz, recording.marks)
    return summaries


def share(count, total):
    """COUNT as a percentage of TOTAL, 0 where TOTAL is."""
    return PERCENT * count / total if total else 0.0


def step_text(step):
    """One STEP summary as a terminal line, with durations in milliseconds."""
    name = step.name + (STEP_LANE % step.lane if step.lane else "")
    incomplete = STEP_INCOMPLETE % (step.unfinished, step.unmatched) if step.unfinished or step.unmatched else ""
    if not step.durations_ns:
        return STEP_WITHOUT_DURATIONS % name + incomplete
    durations = [duration / NANOSECONDS_PER_MILLISECOND for duration in step.durations_ns]
    figures = (sum(durations), statistics.fmean(durations), statistics.median(durations), min(durations), max(durations))
    return STEP_LINE % ((name, len(durations)) + figures) + incomplete


def text(summaries):
    """SUMMARIES, CoreSummary objects, as the lines the terminal shows."""
    lines = []
    for summary in summaries:
        figures = (summary.samples, summary.overwrote, summary.short_chains)
        if summary.guest in GUEST_NAMES:
            lines.append(GUEST_CORE_LINE % ((summary.number, GUEST_NAMES[summary.guest]) + figures))
        else:
            lines.append(CORE_LINE % ((summary.number,) + figures))
        lines.extend(ENTRY_LINE % (share(count, summary.samples), count, name) for name, count in summary.functions)
        if summary.guest in GUEST_NAMES:
            lines.append(GUEST_LINE % (GUEST_NAMES[summary.guest], summary.guest_samples))
            lines.extend(ENTRY_LINE % (share(count, summary.guest_samples), count, GUEST_ADDRESS_FORMAT % address)
                         for address, count in summary.guest_addresses)
        lines.extend(step_text(step) for step in summary.steps)
    return "\n".join(lines)

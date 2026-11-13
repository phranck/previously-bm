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
and the NeXT's own code shows only here.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import dataclasses

import profiler_recording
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
# How the summary names the emulated CPUs.
GUEST_NAMES = {GuestCpu.M68K: "m68k", GuestCpu.I860: "i860"}
# How an emulated CPU's address is printed: eight hexadecimal digits.
GUEST_ADDRESS_FORMAT = "0x%08x"
# The lines of the summary: a core's head line, a core's head line for one
# that emulates a CPU, a function's or an address's line, and the line before
# a CPU's addresses.
CORE_LINE = "Core %d: %d samples, %d records overwritten, %d with at most one return address"
GUEST_CORE_LINE = "Core %d, %s: %d samples, %d records overwritten, %d with at most one return address"
ENTRY_LINE = "  %5.1f%%  %7d  %s"
GUEST_LINE = "  %s addresses, in %d samples taken while it ran:"


@dataclasses.dataclass
class CoreSummary:
    """What the summary says of core number NUMBER, which emulates GUEST:
    its SAMPLES, the records its ring OVERWROTE, its samples with
    SHORT_CHAINS, its FUNCTIONS and, for an emulated CPU, its GUEST_ADDRESSES,
    each a list of (name or address, samples) of the TOP most sampled, and
    GUEST_SAMPLES, the samples taken while that CPU ran."""

    number: int
    guest: GuestCpu
    samples: int = 0
    overwrote: int = 0
    short_chains: int = 0
    functions: list = dataclasses.field(default_factory=list)
    guest_samples: int = 0
    guest_addresses: list = dataclasses.field(default_factory=list)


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
    """The CoreSummary of each of RECORDING's cores, core 0's first."""
    return [summarize_core(number, core, symbols) for number, core in enumerate(recording.cores)]


def share(count, total):
    """COUNT as a percentage of TOTAL, 0 where TOTAL is."""
    return PERCENT * count / total if total else 0.0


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
    return "\n".join(lines)

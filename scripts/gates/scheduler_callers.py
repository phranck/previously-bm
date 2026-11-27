#!/usr/bin/env python3
"""Checks who can reach Circle's scheduler in a linked kernel.

    scheduler_callers.py LISTING...
    scheduler_callers.py --print LISTING...

Circle's scheduler switches tasks for core 0 alone, so every function from
which one of its entries can be reached has to run on core 0. The gate starts
at the entries and follows every call and branch upward, caller by caller, to
the functions at the top of each chain: the ones nothing calls directly. Such
a function runs from the reset vector, as a task or through a pointer, and
somebody has to have read on which core. The functions that were read stand
in `scheduler_callers.txt` beside this file, one demangled name a line, each
group with its reason. The gate fails for every other function at the top of
a chain, and it prints that function's shortest chain down to the entry.

A new call anywhere along a chain therefore fails the build: its caller, or
whatever calls that, becomes a function at the top that nobody has read.

The gate also fails for a listed function that starts no chain in the
listing, so the list holds what a kernel shows and nothing else. A function
that comes back later is then read again.

`LISTING` is the disassembly Circle's build writes beside a kernel,
`build/<board>/previously-<board>.lst`, with demangled names. Each board's
kernel build runs the gate on its own listing (`scripts/build/kernel.mk`).
`--print` prints every function at the top of a chain, sorted, in the form
of the list, and checks nothing: it is how the list is written after a
function was read.

The gate follows a call and a tail call. It does not follow a call through a
pointer, so a chain ends where a pointer starts it, and a function that is
called both directly and through a pointer is judged by its direct callers.
Circle itself counts a yield, a sleep or a wait for a set event that reaches
it on another core and stops the system on a call that needs a task
(`CScheduler::GetSecondaryCoreCalls()` in the Circle fork), and
`tests/pi/checks.py` reads that count on the boards.
"""

import argparse
import collections
import pathlib
import re
import sys

#: The reviewed functions, beside this file.
REVIEWED_LIST = pathlib.Path(__file__).with_name("scheduler_callers.txt")

#: A function's first line in the listing: its address and its name.
FUNCTION_HEADER = re.compile(r"^[0-9a-f]+ <(?P<name>.+)>:$")

#: An instruction whose last operand is an address with the symbol it lies in.
INSTRUCTION = re.compile(r"^\s+[0-9a-f]+:\s+[0-9a-f]{8}\s+(?P<mnemonic>\S+)\s(?:.*\s)?[0-9a-f]+ <(?P<name>.+)>$")

#: The instructions that go to another function: a call, a branch, which is a
#: tail call when it leaves its function, and the conditional branches.
BRANCHES = frozenset({"bl", "b", "cbz", "cbnz", "tbz", "tbnz"})

#: How a conditional branch's mnemonic starts, before its condition: `b.eq`.
CONDITIONAL_BRANCH = "b."

#: How the listing marks an address inside a symbol and not at its start.
INSIDE_A_SYMBOL = re.compile(r"[+-]0x[0-9a-f]+$")

#: What starts a line of the reviewed list that is not a function's name.
COMMENT_MARK = "#"

#: What stands between two functions of a printed chain.
CHAIN_ARROW = " -> "

#: The scheduler's entries by the start of their demangled names: every
#: method of `CScheduler`, a wait for an event, every method of `CMutex`, a
#: semaphore's waits, and the making, starting, suspending and ending of a
#: task.
ENTRY_PREFIXES = (
    "CScheduler::",
    "CSynchronizationEvent::Wait(",
    "CSynchronizationEvent::WaitWithTimeout(",
    "CMutex::",
    "CSemaphore::Down(",
    "CSemaphore::DownWithTimeout(",
    "CTask::CTask(",
    "CTask::Start(",
    "CTask::Suspend(",
    "CTask::Terminate(",
    "CTask::WaitForTermination(",
)

#: The methods of `CScheduler` any core may call: they read one word.
FREE_ENTRIES = frozenset({"CScheduler::Get()", "CScheduler::GetSecondaryCoreCalls() const"})

#: The C library's function that runs the static objects' destructors, through
#: pointers the gate cannot follow. The kernel's and the network's destructors
#: enter the scheduler, so whatever reaches this function counts as reaching
#: the scheduler. The kernel's own `exit()` runs no destructor
#: (`boards/raspberry-pi/kernel/exit.cpp`), so nothing calls the function.
DESTRUCTOR_RUNNER = "__call_exitprocs"

#: The classes the scheduler is made of. Their methods call each other's
#: entries as part of the scheduler, so the gate follows no chain through one
#: that is not an entry itself: an event is set from any core.
SCHEDULER_PREFIXES = ("CScheduler::", "CTask::", "CMutex::", "CSemaphore::", "CSynchronizationEvent::")


def is_entry(name: str) -> bool:
    """Whether a function is one of the entries the chains start at.

    @param name A function's demangled name, as the listing prints it.
    @returns `True` for `DESTRUCTOR_RUNNER` and for a name that starts with
        one of `ENTRY_PREFIXES` and is not in `FREE_ENTRIES`.
    """
    return name == DESTRUCTOR_RUNNER or (name.startswith(ENTRY_PREFIXES) and name not in FREE_ENTRIES)


def is_scheduler(name: str) -> bool:
    """Whether a function belongs to the scheduler's own classes.

    @param name A function's demangled name.
    @returns `True` for a name that starts with one of `SCHEDULER_PREFIXES`.
    """
    return name.startswith(SCHEDULER_PREFIXES)


def direct_callers(listing_lines) -> dict[str, set[str]]:
    """Reads from a listing who calls whom.

    @param listing_lines The lines of a kernel's listing, in order.
    @returns Every function of the listing with the functions that call it or
        branch to its start; an empty set for one nothing calls. A function's
        branch to itself, an instruction that is no branch and an address
        inside a function and not at its start are left out.
    """
    callers: dict[str, set[str]] = {}
    function = None
    for line in listing_lines:
        line = line.rstrip("\n")
        header = FUNCTION_HEADER.match(line)
        if header:
            function = header["name"]
            callers.setdefault(function, set())
            continue
        instruction = INSTRUCTION.match(line)
        if not instruction or function is None:
            continue
        mnemonic = instruction["mnemonic"]
        if mnemonic not in BRANCHES and not mnemonic.startswith(CONDITIONAL_BRANCH):
            continue
        name = instruction["name"]
        if INSIDE_A_SYMBOL.search(name) or name == function:
            continue
        callers.setdefault(name, set()).add(function)
    return callers


def steps_to_entries(callers: dict[str, set[str]]) -> dict[str, str]:
    """Finds every function outside the scheduler from which an entry can be reached.

    @param callers What `direct_callers()` read.
    @returns Each such function with the function it calls on its shortest
        way to an entry. The entries themselves and the other functions of the
        scheduler's classes are not in it, and no chain runs through them.
    """
    step: dict[str, str] = {}
    queue = collections.deque(sorted(name for name in callers if is_entry(name)))
    while queue:
        callee = queue.popleft()
        for caller in sorted(callers.get(callee, ())):
            if caller in step or is_entry(caller) or is_scheduler(caller):
                continue
            step[caller] = callee
            queue.append(caller)
    return step


def chain_tops(callers: dict[str, set[str]], step: dict[str, str]) -> set[str]:
    """Picks the functions at the top of the chains.

    @param callers What `direct_callers()` read.
    @param step What `steps_to_entries()` found.
    @returns The functions of `step` that no function outside the scheduler's
        classes calls. Functions that call each other in a ring nothing else
        calls have no such function above them, so each function no chain
        from a top reaches counts as a top as well.
    """
    tops = {function for function in step if all(is_scheduler(caller) for caller in callers.get(function, ()))}
    callees: dict[str, set[str]] = {}
    for function in step:
        for caller in callers.get(function, ()):
            if caller in step:
                callees.setdefault(caller, set()).add(function)
    reached = set(tops)
    work = list(tops)
    while work:
        for callee in callees.get(work.pop(), ()):
            if callee not in reached:
                reached.add(callee)
                work.append(callee)
    return tops | (set(step) - reached)


def chain(function: str, step: dict[str, str]) -> list[str]:
    """Follows a function's shortest way to an entry.

    @param function A function of `step`.
    @param step What `steps_to_entries()` found.
    @returns The functions from `function` down to the entry, both included.
    """
    names = [function]
    while names[-1] in step:
        names.append(step[names[-1]])
    return names


def reviewed_functions(text: str) -> set[str]:
    """Reads the reviewed list.

    @param text The content of `scheduler_callers.txt`.
    @returns The functions' names: every line that is not empty and does not
        start with `COMMENT_MARK`, without the white space around it.
    """
    lines = (line.strip() for line in text.splitlines())
    return {line for line in lines if line and not line.startswith(COMMENT_MARK)}


def chains_by_top(listing_lines) -> dict[str, list[str]]:
    """Finds a listing's chains into the scheduler.

    @param listing_lines The lines of a kernel's listing, in order.
    @returns Each function at the top of a chain with its chain as `chain()`
        gives it; empty for a listing in which nothing reaches an entry.
    """
    callers = direct_callers(listing_lines)
    step = steps_to_entries(callers)
    return {top: chain(top, step) for top in chain_tops(callers, step)}


def main(arguments: list[str]) -> int:
    """Runs the gate over the listings on the command line.

    @param arguments The command line without the program's name.
    @returns `0` if every listing's tops are exactly the reviewed functions,
        or after `--print`; `1` if a listing holds a top that is not reviewed
        or lacks a chain for a reviewed function.
    """
    parser = argparse.ArgumentParser(description="Checks who can reach Circle's scheduler in a linked kernel.")
    parser.add_argument("listings", nargs="+", type=pathlib.Path, metavar="LISTING")
    parser.add_argument("--print", dest="print_tops", action="store_true")
    options = parser.parse_args(arguments)

    reviewed = set() if options.print_tops else reviewed_functions(REVIEWED_LIST.read_text())
    unreviewed_found = False
    unused_found = False
    for listing in options.listings:
        with listing.open(errors="replace") as lines:
            chains = chains_by_top(lines)
        if options.print_tops:
            for top in sorted(chains):
                print(top)
            continue
        for top in sorted(chains.keys() - reviewed):
            unreviewed_found = True
            names = chains[top]
            print(f"{listing}: {top} is not reviewed and reaches {names[-1]}: {CHAIN_ARROW.join(names)}", file=sys.stderr)
        for name in sorted(reviewed - chains.keys()):
            unused_found = True
            print(f"{listing}: {name} is reviewed and starts no chain here", file=sys.stderr)
    if unreviewed_found:
        print(
            "Nothing calls the first function of a chain above directly: it runs from the reset vector, as a task "
            "or through a pointer, or not at all. Read on which core. One that runs on core 0 only, or that "
            f"nothing in the kernel calls, goes into {REVIEWED_LIST} with its reason; any other must not reach "
            "the scheduler.",
            file=sys.stderr,
        )
    if unused_found:
        print(
            f"A reviewed function that starts no chain is removed from {REVIEWED_LIST}: the function is gone, has "
            "a direct caller now or no longer reaches the scheduler.",
            file=sys.stderr,
        )
    return 1 if unreviewed_found or unused_found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""Tests of profiler_stacks.py: the call stack of a sample in a leaf that
keeps no frame record names its caller from the link register, the stack of
a non-leaf names its callers from the chain alone, and a return address is
named by the call before it.

    python3 tests/pi/profiler_stacks_test.py

Only Python's standard library is needed (docs/adr/0008).
"""

import unittest

import profiler_stacks
from profiler_recording import Sample
from profiler_symbols import Function, SymbolTable

# Four functions: OUTER calls CALLER, which calls LEAF; NEXT follows CALLER
# right after its end.
OUTER = Function(0x1000, 0x1100, "outer")
CALLER = Function(0x2000, 0x2100, "caller")
NEXT = Function(0x2100, 0x2200, "next")
LEAF = Function(0x3000, 0x3040, "leaf")
SYMBOLS = SymbolTable([OUTER, CALLER, NEXT, LEAF])
# Where OUTER's call of CALLER returns to, and where CALLER's call of LEAF
# returns to, each one instruction after its call.
INTO_OUTER = 0x1044
INTO_CALLER = 0x2024
# A return address right after a call that is CALLER's last instruction,
# which is NEXT's first.
AFTER_CALLERS_END = 0x2100
# A program counter in LEAF and one in CALLER.
LEAF_PC = 0x3010
CALLER_PC = 0x2030
# An address in no function.
NOWHERE = 0x9000
# The time every sample here has; stacks do not depend on it.
TICKS = 1


def sample(pc, lr, *frames):
    """A sample of the kernel alone with PC, LR and FRAMES, innermost first."""
    return Sample(TICKS, pc, lr, 0, tuple(frames))


class CallStackTest(unittest.TestCase):
    """A sample's stack names each function once, the outermost first."""

    def test_leaf_without_a_frame_record(self):
        """In a leaf that keeps no record, the chain begins at its caller's
        record, which names the caller's caller, so the caller is the link
        register's."""
        self.assertEqual(profiler_stacks.call_stack(sample(LEAF_PC, INTO_CALLER, INTO_OUTER), SYMBOLS),
                         ("outer", "caller", "leaf"))

    def test_non_leaf_after_a_call(self):
        """In a function that called another and keeps a record, the link
        register points into the function itself and is left out."""
        self.assertEqual(profiler_stacks.call_stack(sample(CALLER_PC, INTO_CALLER, INTO_OUTER), SYMBOLS),
                         ("outer", "caller"))

    def test_non_leaf_before_its_first_call(self):
        """In a function that keeps a record and has called nothing yet, the
        link register is the chain's first return address and is left out."""
        self.assertEqual(profiler_stacks.call_stack(sample(CALLER_PC, INTO_OUTER, INTO_OUTER), SYMBOLS),
                         ("outer", "caller"))

    def test_call_at_a_functions_end(self):
        """A return address past the end of the calling function names that
        function, by the call before it."""
        self.assertEqual(profiler_stacks.call_stack(sample(LEAF_PC, AFTER_CALLERS_END, INTO_OUTER), SYMBOLS),
                         ("outer", "caller", "leaf"))

    def test_no_link_register(self):
        """A link register of 0 names nothing."""
        self.assertEqual(profiler_stacks.call_stack(sample(LEAF_PC, profiler_stacks.NO_ADDRESS, INTO_CALLER), SYMBOLS),
                         ("caller", "leaf"))

    def test_address_in_no_function(self):
        """An address in no function is named as itself."""
        self.assertEqual(profiler_stacks.call_stack(sample(NOWHERE, 0), SYMBOLS),
                         ("0x%08x" % NOWHERE,))


if __name__ == "__main__":
    unittest.main()

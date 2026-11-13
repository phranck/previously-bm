#!/usr/bin/env python3
"""Tests what a test build's profiler reads under the top of a core's
exception stack (boards/raspberry-pi/profiler/sampler.cpp): Circle's
IRQStub pushes the interrupted code's x29 and x30 first, and elr_el1 with
spsr_el1 second.

    python3 tests/circle/irq_stub_test.py
"""

import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Circle's interrupt and exception stubs for AArch64, in the pinned sources.
STUB = os.path.join(ROOT, "third_party", "circle-stdlib", "libs", "circle", "lib", "exceptionstub64.S")


def instructions(label):
    """The instructions after a label of the stub, without comments and
    preprocessor lines, each with single spaces between its parts."""
    with open(STUB, encoding="utf-8") as stub:
        lines = stub.read().split(label + ":\n", 1)[1].splitlines()
    found = []
    for line in lines:
        code = re.sub(r"/\*.*?\*/", "", line).strip()
        if code and not code.startswith("#"):
            found.append(" ".join(code.split()))
    return found


class IrqStubTest(unittest.TestCase):
    """The first instructions of IRQStub, which put what the profiler reads
    at fixed places under the top of the exception stack."""

    def test_the_interrupted_frame_record_is_pushed_first(self):
        self.assertEqual(instructions("IRQStub")[0], "stp x29, x30, [sp, #-16]!")

    def test_the_program_counter_is_pushed_second(self):
        self.assertEqual(instructions("IRQStub")[1:4],
                         ["mrs x29, elr_el1", "mrs x30, spsr_el1", "stp x29, x30, [sp, #-16]!"])


if __name__ == "__main__":
    unittest.main()

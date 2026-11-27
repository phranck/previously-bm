#!/usr/bin/env python3
"""Tests of the gate over who can reach Circle's scheduler (`scheduler_callers.py`).

Each case gives the gate a few lines in the form of a kernel's listing and
checks which chains it reports. Run by `make test`.
"""

import contextlib
import io
import pathlib
import tempfile
import unittest
import unittest.mock

import scheduler_callers

#: A reviewed task, which may reach the scheduler.
REVIEWED_TASK = "prvsly::AdminTask::Run()"

#: A function nothing calls, which nobody has read.
NEW_TOP = "prvsly::Emulator::Step()"

#: The function `NEW_TOP` calls, which calls an entry.
MIDDLE = "prvsly::Emulator::Wait(std::span<unsigned char const, 18446744073709551615ul>)"

#: A listing with one chain for each thing the gate has to tell apart. Its
#: tops are `REVIEWED_TASK`, `NEW_TOP`, `Conditional()`, `Fatal()`,
#: `OnlyTheSchedulerCalls()`, `RingOne()` and `RingTwo()`.
LISTING = f"""
0000000000080000 <{REVIEWED_TASK}>:
   80000:\t940bc924 \tbl\t377130 <CScheduler::Yield()>
   80004:\td65f03c0 \tret

0000000000080100 <{NEW_TOP}>:
   80100:\t940bc900 \tbl\t80200 <{MIDDLE}>
   80104:\td65f03c0 \tret

0000000000080200 <{MIDDLE}>:
   80200:\t140bc0f8 \tb\t377200 <CScheduler::MsSleep(unsigned int)>

0000000000080300 <AddressTaker()>:
   80300:\t10000000 \tadr\tx0, 377130 <CScheduler::Yield()>
   80304:\t90000000 \tadrp\tx0, 4f8000 <CScheduler::s_pThis>
   80308:\td65f03c0 \tret

0000000000080400 <Looper()>:
   80400:\t14000004 \tb\t80410 <Looper()+0x10>
   80404:\t940bc924 \tbl\t377140 <CScheduler::Yield()+0x10>
   80408:\t97ffffff \tbl\t80400 <Looper()>
   8040c:\td65f03c0 \tret

0000000000080500 <Reader()>:
   80500:\t940bc924 \tbl\t377400 <CScheduler::Get()>
   80504:\t940bc924 \tbl\t377500 <CScheduler::GetSecondaryCoreCalls() const>
   80508:\t940bc924 \tbl\t377600 <CSynchronizationEvent::Set()>
   8050c:\td65f03c0 \tret

0000000000080600 <Conditional()>:
   80600:\tb4000040 \tcbz\tx0, 377130 <CScheduler::Yield()>
   80604:\t54000041 \tb.ne\t377300 <CSynchronizationEvent::Wait()>
   80608:\td65f03c0 \tret

0000000000080700 <Fatal()>:
   80700:\t940bc924 \tbl\t80800 <exit>

0000000000080800 <exit>:
   80800:\t940bc924 \tbl\t80900 <__call_exitprocs>

0000000000080900 <__call_exitprocs>:
   80900:\td65f03c0 \tret

0000000000080a00 <OnlyTheSchedulerCalls()>:
   80a00:\t940bc924 \tbl\t377130 <CScheduler::Yield()>

0000000000080b00 <RingOne()>:
   80b00:\t940bc924 \tbl\t80c00 <RingTwo()>

0000000000080c00 <RingTwo()>:
   80c00:\t940bc924 \tbl\t80b00 <RingOne()>
   80c04:\t940bc924 \tbl\t377130 <CScheduler::Yield()>

0000000000377130 <CScheduler::Yield()>:
  377130:\td65f03c0 \tret

0000000000377200 <CScheduler::MsSleep(unsigned int)>:
  377200:\t940bc924 \tbl\t377130 <CScheduler::Yield()>

0000000000377300 <CSynchronizationEvent::Wait()>:
  377300:\td65f03c0 \tret

0000000000377600 <CSynchronizationEvent::Set()>:
  377600:\t940bc924 \tbl\t377800 <CScheduler::WakeTasks(CTask**)>

0000000000377700 <CTask::TaskEntry(void*)>:
  377700:\t940bc924 \tbl\t80a00 <OnlyTheSchedulerCalls()>

0000000000377800 <CScheduler::WakeTasks(CTask**)>:
  377800:\td65f03c0 \tret
""".splitlines()


#: Every top of `LISTING`.
ALL_TOPS = frozenset(
    {REVIEWED_TASK, NEW_TOP, "Conditional()", "Fatal()", "OnlyTheSchedulerCalls()", "RingOne()", "RingTwo()"}
)

#: A function `LISTING` does not hold, as one that was removed from the kernel.
GONE = "prvsly::RemovedTask::Run()"


class Chains(unittest.TestCase):
    """Which chains the gate finds in a listing."""

    def setUp(self):
        """Reads `LISTING` once for each case."""
        self.chains = scheduler_callers.chains_by_top(LISTING)

    def test_a_direct_caller_nothing_calls_is_a_top(self):
        """A function that calls an entry and has no caller starts a chain of two."""
        self.assertEqual(self.chains[REVIEWED_TASK], [REVIEWED_TASK, "CScheduler::Yield()"])

    def test_a_chain_is_followed_to_its_top(self):
        """A caller of a caller is the top, through a tail call and a name that holds angle brackets."""
        self.assertEqual(self.chains[NEW_TOP], [NEW_TOP, MIDDLE, "CScheduler::MsSleep(unsigned int)"])
        self.assertNotIn(MIDDLE, self.chains)

    def test_a_conditional_branch_is_followed(self):
        """A branch on a condition to an entry counts like a call."""
        self.assertIn("Conditional()", self.chains)

    def test_an_address_is_no_call(self):
        """An instruction that only forms an address starts no chain, also where a page starts at a symbol."""
        self.assertNotIn("AddressTaker()", self.chains)

    def test_an_address_inside_a_symbol_is_no_call(self):
        """A branch into the middle of an entry starts no chain, and a function's call of itself is no caller."""
        self.assertNotIn("Looper()", self.chains)

    def test_what_any_core_may_call_starts_no_chain(self):
        """`CScheduler::Get()`, the count and the setting of an event are free, though setting an event wakes tasks."""
        self.assertNotIn("Reader()", self.chains)

    def test_the_scheduler_itself_is_no_top(self):
        """No function of the scheduler's classes is reported."""
        self.assertFalse([top for top in self.chains if scheduler_callers.is_scheduler(top)])

    def test_a_function_only_the_scheduler_calls_is_a_top(self):
        """A caller from the scheduler's classes does not hide the function it calls."""
        self.assertIn("OnlyTheSchedulerCalls()", self.chains)

    def test_what_runs_the_destructors_is_an_entry(self):
        """A chain to the C library's `exit()` is reported down to `__call_exitprocs`."""
        self.assertEqual(self.chains["Fatal()"], ["Fatal()", "exit", "__call_exitprocs"])

    def test_a_ring_nothing_calls_is_reported(self):
        """Functions that call each other and that nothing else calls are tops, each of them."""
        self.assertIn("RingOne()", self.chains)
        self.assertIn("RingTwo()", self.chains)

    def test_these_are_all_the_tops(self):
        """The listing holds no other chain."""
        self.assertEqual(set(self.chains), ALL_TOPS)


class ReviewedList(unittest.TestCase):
    """How the reviewed list is read."""

    def test_a_name_is_read_without_the_space_around_it(self):
        """A line names its function without the white space around it."""
        self.assertEqual(scheduler_callers.reviewed_functions(f"  {REVIEWED_TASK}  \n"), {REVIEWED_TASK})

    def test_a_comment_is_no_function(self):
        """A comment line and an empty line of the list name nothing."""
        self.assertEqual(scheduler_callers.reviewed_functions("# CScheduler::Yield()\n\n"), set())


class CommandLine(unittest.TestCase):
    """What the gate prints and returns."""

    def run_gate(self, reviewed_names, *options: str) -> tuple[int, str, str]:
        """Runs the gate over `LISTING` in a file.

        @param reviewed_names The functions the reviewed list names, any number of them.
        @param options What stands before the listing on the command line.
        @returns The gate's result, what it printed, and what it printed as errors.
        """
        with tempfile.TemporaryDirectory() as folder:
            listing = pathlib.Path(folder) / "kernel.lst"
            listing.write_text("\n".join(LISTING))
            reviewed = pathlib.Path(folder) / "reviewed.txt"
            reviewed.write_text("".join(f"{name}\n" for name in sorted(reviewed_names)))
            printed, errors = io.StringIO(), io.StringIO()
            with (
                unittest.mock.patch.object(scheduler_callers, "REVIEWED_LIST", reviewed),
                contextlib.redirect_stdout(printed),
                contextlib.redirect_stderr(errors),
            ):
                result = scheduler_callers.main([*options, str(listing)])
        return result, printed.getvalue(), errors.getvalue()

    def test_a_list_of_exactly_the_tops_passes(self):
        """The gate returns `0` and prints no error where the list names the listing's tops and nothing else."""
        result, _, errors = self.run_gate(ALL_TOPS)
        self.assertEqual((result, errors), (0, ""))

    def test_an_unreviewed_top_fails_with_its_chain(self):
        """The gate returns `1` and prints the chain from the top down to the entry, and no reviewed top."""
        result, _, errors = self.run_gate(ALL_TOPS - {NEW_TOP})
        self.assertEqual(result, 1)
        self.assertIn(f"{NEW_TOP} -> {MIDDLE} -> CScheduler::MsSleep(unsigned int)", errors)
        self.assertNotIn(f"{REVIEWED_TASK} is not reviewed", errors)

    def test_a_listed_function_below_the_top_passes_nothing(self):
        """A listed function in the middle of a chain leaves its top unreviewed and is itself one that starts no chain."""
        result, _, errors = self.run_gate((ALL_TOPS - {NEW_TOP}) | {MIDDLE})
        self.assertEqual(result, 1)
        self.assertIn(f"{NEW_TOP} is not reviewed", errors)
        self.assertIn(f"{MIDDLE} is reviewed and starts no chain here", errors)

    def test_a_reviewed_function_that_starts_no_chain_fails(self):
        """The gate returns `1` for a listed function the listing holds no chain for, and reports no top."""
        result, _, errors = self.run_gate(ALL_TOPS | {GONE})
        self.assertEqual(result, 1)
        self.assertIn(f"{GONE} is reviewed and starts no chain here", errors)
        self.assertNotIn("is not reviewed", errors)

    def test_print_lists_the_tops_and_checks_nothing(self):
        """`--print` returns `0` and prints each top on a line of its own, whatever the list names."""
        result, printed, _ = self.run_gate({GONE}, "--print")
        self.assertEqual(result, 0)
        self.assertEqual(printed.splitlines(), sorted(ALL_TOPS))


if __name__ == "__main__":
    unittest.main()

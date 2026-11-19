# Every change to Circle meets one hardening bar

A change to Circle is done only when all of the points below hold, whether it sits in a review pull request of `phranck/circle` or on the integration branch, and whether it is new or already there. What goes to upstream is the fix and the test that fails without it. A check of a rule that only Previously sets stays on the integration branch.

1. **Circle's documentation is read as it is written.** A fix rests only on what Circle's documentation, its code or its maintainer says. A "should" is a recommendation and not a rule, and what a sentence leaves open stays open. `doc/multicore.txt` says the scheduler "should always run on core 0", and there are applications that run it on another core. Where a fix depends on a sentence that allows more than one reading, the reading is settled with phranck before the fix is built.
2. **A rule of Previously's own is enforced on the integration branch alone.** Where Previously relies on a rule that Circle does not set, such as core 0 alone running Circle's scheduler, the integration branch checks it. A call that breaks it is refused or contained, and it is reported with enough to find the caller. It never passes silently, and the check does not depend on `NDEBUG`. A pull request for upstream holds no such check.
3. **A host test fails without the change.** The test builds Circle's real source files, in `tests/circle/` for the integration branch and in Circle's own `unittest/` for a pull request upstream. It is run once against the code without the change, and it has to end with a failure there. A test that hangs where it should fail does not count.
4. **A gate reads what the build can show.** Where the linked kernel shows whether a rule of point 2 holds, such as the callers of a function, each board's kernel build reads it and fails when the rule is broken.
5. **The hardware evidence is counted.** The pull request names the boards, the runs and the failures, and it says what the runs do not show. A fault that showed in some starts and not in others needs 30 starts in a row without it on each board, which puts its rate below 10 % with 95 % confidence.
6. **The limits are written down.** What the change does not cover stands in the pull request, and in `patches/README.md` where it concerns the kernel.
7. **Somebody who did not write it reads it.** The reviewer gets the diff and the sentences of Circle's documentation or code it rests on, not the author's conclusion.
8. **The text is generic.** Code, commit and pull request name nothing of Previously, its boards or its network, so the change reads as one for any user of Circle.

## Consequences

- The open review pull requests are audited against this bar, and one that falls short is reworked. A check of a rule that Circle does not set leaves the review pull request and stays on the integration branch.
- A pull request against `rsta2/circle` is opened only for a change whose review pull request meets the bar, and only when phranck says so. Until then the work stays in the two forks.

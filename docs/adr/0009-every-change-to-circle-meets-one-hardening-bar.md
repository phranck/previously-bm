# Every change to Circle meets one hardening bar

A change to Circle is done only when all of the points below hold, whether it sits in a review pull request of `phranck/circle` or on the integration branch, and whether it is new or already there. Every one of them is meant for upstream, where other projects build on it, so a fix that removes one occurrence of a fault while the cause stays possible is not enough.

1. **The rule is enforced where it can be broken.** Where a fix rests on a rule, such as "the scheduler switches tasks for core 0 alone", Circle itself checks the rule. A call that breaks it is refused or contained, and it is reported with enough to find the caller. It never passes silently, and the check does not depend on `NDEBUG`.
2. **A host test fails without the change.** The test in `tests/circle/` builds Circle's real source files. It is run once against the code without the change, and it has to end with a failure there. A test that hangs where it should fail does not count.
3. **A gate reads what the build can show.** Where the linked kernel shows whether the rule holds, such as the callers of a function, each board's kernel build reads it and fails when the rule is broken.
4. **The hardware evidence is counted.** The pull request names the boards, the runs and the failures, and it says what the runs do not show. A fault that showed in some starts and not in others needs 30 starts in a row without it on each board, which puts its rate below 10 % with 95 % confidence.
5. **The limits are written down.** What the change does not cover stands in the pull request, and in `patches/README.md` where it concerns the kernel.
6. **Somebody who did not write it reads it.** The reviewer gets the diff and the rule, not the author's conclusion.
7. **The text is generic.** Code, commit and pull request name nothing of Previously, its boards or its network, so the change reads as one for any user of Circle.

## Consequences

- The open review pull requests are audited against this bar, and one that falls short is reworked.
- A pull request against `rsta2/circle` is opened only for a change whose review pull request meets the bar. Until then the work stays in the two forks.

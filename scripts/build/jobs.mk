#
# How many jobs a build runs at once, and the flags that give them to a
# sub-make.
#
# PRVSLY_JOBS is the number of jobs, one per core of the computer by
# default; PRVSLY_JOBS=1 on the command line builds and tests one thing at a
# time. $(PRVSLY_SUBMAKE_JOBS) goes on the command line of each sub-make the
# Makefile starts:
#
#   -j$(PRVSLY_JOBS) where this make runs one job at a time, as a plain make
#   does, so the sub-make starts the job server its own sub-makes share.
#   Nothing where this make already has a job server (make -jN, or a
#   sub-make of one), whose jobs the sub-make shares; a -j of its own would
#   make it leave that server and run PRVSLY_JOBS more.
#
# --output-sync=target follows -j where make has it (GNU Make 4 and later,
# not the 3.81 of Xcode), so each target's output stands together; the
# recipes print one line a step and a test's own output only where it fails
# (scripts/build/host_tests.mk), which reads the same either way.
#

# The cores of the computer: macOS's sysctl, Linux's nproc, or 1.
PRVSLY_JOBS ?= $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 1)
# The words of MAKEFLAGS that say this make has a job server: GNU Make 3.81
# writes --jobserver-fds and -j, 4 and later --jobserver-auth and -jN; -j
# alone, without a number, runs as many jobs as there are targets.
prvsly_jobserver_words := --jobserver% -j% j
# Recursive, so it reads MAKEFLAGS as the recipe runs, once make has set it.
PRVSLY_SUBMAKE_JOBS = $(if $(filter $(prvsly_jobserver_words),$(MAKEFLAGS)),,-j$(PRVSLY_JOBS) \
	$(if $(filter output-sync,$(.FEATURES)),--output-sync=target))

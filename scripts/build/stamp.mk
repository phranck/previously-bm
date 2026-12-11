#
# Stamp files, for what make can't see change on its own: the flags or
# defines something was built with.
#
# $(call prvsly_write_if_changed,FILE,TEXT) writes TEXT to FILE only when
# FILE does not hold it yet, so FILE's time says when TEXT last changed and
# what depends on FILE is rebuilt then and only then. It runs while the
# makefile is read, before any rule: Circle's Rules.mk makes the .d files
# first, and a header missing then is recorded without its folder, which no
# rule can make.
#
# Each reading writes TEXT to a file of its own beside FILE and moves it
# over FILE in one step, because scripts/gates/tidy.sh reads a makefile many
# times at once: with one shared file, a reading compares a file another is
# still writing, finds it different and moves it over FILE, which gives
# FILE a new time and every file that depends on it a rebuild.

# A make that only asks (-n or -q) writes FILE only where it is missing, since
# FILE is a prerequisite no rule makes, and leaves one that is there as the
# last build wrote it: scripts/build/release_inputs.py asks with -q for a
# release's inputs (PRVSLY_TEST_API=0) while scripts/gates/tidy.sh reads the
# test build's stamp in the same folder (#822).
prvsly_write_if_changed = $(shell { test -n '$(prvsly_only_asks)' && test -e $(1); } || \
        { mkdir -p $(dir $(1)) && new=$$(mktemp $(1).XXXXXX) && printf '%s\n' '$(2)' > "$$new" && \
        { cmp -s "$$new" $(1) && rm -f "$$new" || mv "$$new" $(1); }; })

# The word of MAKEFLAGS that holds the single-letter options: the first one
# that is neither a long option nor a setting. GNU make 4 puts it first;
# GNU make 3.81 puts it first without a dash ("sn"), or after the long
# options with one (" --no-print-directory -qp").
prvsly_short_options := $(firstword $(filter-out --% %=%,$(MAKEFLAGS)))
# Non-empty where make was asked with -n or -q only to say what it would do.
prvsly_only_asks := $(findstring n,$(prvsly_short_options))$(findstring q,$(prvsly_short_options))

# A "#" in a call would start a comment; in an assignment "\#" is one.
prvsly_hash := \#

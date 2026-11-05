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

prvsly_write_if_changed = $(shell mkdir -p $(dir $(1)) && \
        new=$$(mktemp $(1).XXXXXX) && printf '%s\n' '$(2)' > "$$new" && \
        { cmp -s "$$new" $(1) && rm -f "$$new" || mv "$$new" $(1); })

# A "#" in a call would start a comment; in an assignment "\#" is one.
prvsly_hash := \#

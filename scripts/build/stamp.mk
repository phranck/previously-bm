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

prvsly_write_if_changed = $(shell mkdir -p $(dir $(1)) && \
        printf '%s\n' '$(2)' > $(1).new && \
        { cmp -s $(1).new $(1) && rm -f $(1).new || mv $(1).new $(1); })

# A "#" in a call would start a comment; in an assignment "\#" is one.
prvsly_hash := \#

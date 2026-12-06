#
# MAME's i860 decoder as the NeXTdimension's core builds it in
# (emulator/dimension/i860.cpp), for every build of that file: the desktop
# simulator (scripts/build/desktop.mk), the kernels (scripts/build/kernel.mk)
# and the host tests (scripts/build/host_tests.mk). A build applies the
# patches of patches/mame-i860/, in the order of their names, to a copy of
# third_party/mame-i860/i860dec.hxx in MAME_I860_PATCHED_DIR
# (scripts/build/patched_copy.mk). The including makefile sets that folder
# inside its own build folder before it reads this, so builds that run at
# once never write the same copy. third_party/mame-i860 stays as
# scripts/build/fetch_mame_i860.py fetched it.
#
# MAME_I860_FLAGS gives the copy's folder as a folder of system headers, so
# i860.cpp includes the decoder as <i860dec.hxx> and the bar's warnings and
# clang-tidy leave MAME's code alone, as they leave Previous's and zlib's.
# A compiler's dependency file leaves out a system header, so the core's
# object names MAME_I860_STAMP, which is made once the copy is.
#

include scripts/build/patched_copy.mk

MAME_I860 := third_party/mame-i860
MAME_I860_PATCHES := $(sort $(wildcard patches/mame-i860/*.diff))
MAME_I860_STAMP := $(MAME_I860_PATCHED_DIR)/.patched
MAME_I860_FLAGS := -isystem $(MAME_I860_PATCHED_DIR)

$(MAME_I860_STAMP): $(call prvsly_copy_inputs,$(MAME_I860_PATCHED_DIR),$(MAME_I860),i860dec.hxx,$(MAME_I860_PATCHES))
	@$(call prvsly_copy_and_patch,$(MAME_I860_PATCHED_DIR),$(MAME_I860),i860dec.hxx,$(MAME_I860_PATCHES))
	@touch $@

# The copy alone, which scripts/gates/tidy.sh reads with the core's
# compile line (the Makefile's check targets).
.PHONY: mame-i860-patched
mame-i860-patched: $(MAME_I860_STAMP)

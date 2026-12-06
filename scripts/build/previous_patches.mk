#
# The patches of patches/previous/ and the copies they are applied to, for
# every build of Previous's files: the library the kernels and the desktop
# link (scripts/build/previous_library.mk), and the host tests that compile
# one patched file on its own (emulator/previous/host/module.mk,
# emulator/previous/network/module.mk). The diffs' paths are relative to
# third_party/previous (a/src/dma.c). A build applies them to a copy of the
# files they change, so the working tree stays as the export was made.
#
# scripts/build/patched_copy.mk makes each copy, and makes it again when a
# file it copies or a patch it applies changes, joins its set or leaves it.
#
# PREVIOUS comes from scripts/build/previous_flags.mk, which the including
# makefile reads first.
#

include scripts/build/patched_copy.mk

# The patches, in the order a build applies them. A test gives its own on
# the command line (scripts/build/previous_patches_test.py).
PREVIOUS_PATCHES := $(sort $(wildcard patches/previous/*.diff))

# $(call prvsly_patches_changing,FILE): the patches of PREVIOUS_PATCHES that
# change FILE of third_party/previous/src (slirp/slirp.c), read from their
# "+++ b/" lines as scripts/build/previous_library.mk reads them, in the
# order a build applies them. Empty where none does.
prvsly_patches_changing = $(if $(PREVIOUS_PATCHES),$(sort $(shell grep -lxF '+++ b/src/$(1)' $(PREVIOUS_PATCHES))))

# The export's own folder, the one the patches' paths start from.
PREVIOUS_ROOT := $(patsubst %/src,%,$(PREVIOUS))

# $(call prvsly_patched_copy_inputs,FOLDER,FILES,PATCHES): what the copy in
# FOLDER of FILES of third_party/previous/src with PATCHES applied is made
# from (prvsly_copy_inputs).
prvsly_patched_copy_inputs = $(call prvsly_copy_inputs,$(1),$(PREVIOUS_ROOT),$(addprefix src/,$(2)),$(3))

# $(call prvsly_patched_copy,FOLDER,FILES,PATCHES): the recipe that makes the
# copy: FILES of third_party/previous/src go to FOLDER/src, and PATCHES are
# applied there in their order (prvsly_copy_and_patch).
prvsly_patched_copy = $(call prvsly_copy_and_patch,$(1),$(PREVIOUS_ROOT),$(addprefix src/,$(2)),$(3))

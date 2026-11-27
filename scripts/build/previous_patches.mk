#
# The patches of patches/previous/ and the copies they are applied to, for
# every build of Previous's files: the library the kernels and the desktop
# link (scripts/build/previous_library.mk), and the host tests that compile
# one patched file on its own (emulator/previous/host/module.mk,
# emulator/previous/network/module.mk). The diffs' paths are relative to
# third_party/previous (a/src/dma.c). A build applies them to a copy of the
# files they change, so the working tree stays as the export was made.
#
# A copy is made again when a file it copies or a patch it applies changes,
# and when a patch or a file joins its set or leaves it. Taking a patch away
# leaves nothing whose time make could compare, so a stamp beside each copy's
# folder holds the names of its files and its patches and is rewritten only
# when they change
# (scripts/build/stamp.mk). The stamp is not inside the folder, because
# making the copy empties the folder.
#
# PREVIOUS comes from scripts/build/previous_flags.mk, which the including
# makefile reads first.
#

include scripts/build/stamp.mk

# The patches, in the order a build applies them. A test gives its own on
# the command line (scripts/build/previous_patches_test.py).
PREVIOUS_PATCHES := $(sort $(wildcard patches/previous/*.diff))

# $(call prvsly_patches_changing,FILE): the patches of PREVIOUS_PATCHES that
# change FILE of third_party/previous/src (slirp/slirp.c), read from their
# "+++ b/" lines as scripts/build/previous_library.mk reads them, in the
# order a build applies them. Empty where none does.
prvsly_patches_changing = $(if $(PREVIOUS_PATCHES),$(sort $(shell grep -lxF '+++ b/src/$(1)' $(PREVIOUS_PATCHES))))

# $(call prvsly_patched_copy_inputs,FOLDER,FILES,PATCHES): what the copy in
# FOLDER of FILES of third_party/previous/src with PATCHES applied is made
# from: the files, the patches, and the stamp FOLDER.patches, which this
# writes when FILES or PATCHES name others than it holds.
prvsly_patched_copy_inputs = $(addprefix $(PREVIOUS)/,$(2)) $(3) \
        $(call prvsly_write_if_changed,$(1).patches,$(2) $(3))$(1).patches

# $(call prvsly_patched_copy,FOLDER,FILES,PATCHES): the recipe that makes the
# copy. FOLDER is emptied, FILES of third_party/previous/src are copied to
# FOLDER/src, and PATCHES are applied there in their order. A patch that
# does not apply stops the build.
prvsly_patched_copy = rm -rf $(1) && mkdir -p $(1)/src && \
        for file in $(2); do mkdir -p $(1)/src/$$(dirname $$file) && cp $(PREVIOUS)/$$file $(1)/src/$$file || exit 1; done && \
        for patch in $(3); do echo "  PATCH $$patch"; patch -s -p1 -d $(1) < $$patch || exit 1; done
